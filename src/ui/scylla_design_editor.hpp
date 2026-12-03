#pragma once
#include "framework/tts_voice_catalog.hpp"
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QComboBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QLabel>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <array>
#include <cmath>

// A dialog edits one portable recipe. All normalization happens before
// submission; the Python worker remains authoritative for validation.
class ScyllaDesignEditor final : public QDialog {
    QJsonObject original_,result_;
    QComboBox* count_;
    std::array<QComboBox*,4> parents_{};
    std::array<QCheckBox*,3> overrides_{};
    std::array<std::array<QLineEdit*,4>,4> values_{};
    QLabel* error_;
    static const char* axis(int i){
        static const char* keys[]={"weights","identity","prosody","vocoder"};
        return keys[i];
    }
    static QJsonArray pair(double w){return {1-w,w};}
    void refresh(){
        const int n=count_->currentText().toInt();
        for(int i=0;i<4;++i){
            parents_[i]->setEnabled(i<n);
            for(int a=0;a<4;++a)
                values_[a][i]->setEnabled(i<n&&(a==0||overrides_[a-1]->isChecked()));
        }
    }
    QJsonArray vector(int a,int n,bool& ok)const{
        std::array<double,4> x{};
        double total=0.;
        for(int i=0;i<n;++i){
            bool parsed=false;
            x[i]=values_[a][i]->text().toDouble(&parsed);
            if(!parsed||!std::isfinite(x[i])||x[i]<0.||x[i]>1e9){ok=false;return {};}
            total+=x[i];
        }
        if(total<=0.){ok=false;return {};}
        QJsonArray out;
        for(int i=0;i<n;++i)out.append(std::abs(total-1.)<=1e-12&&x[i]<=1.?x[i]:x[i]/total);
        return out;
    }
public:
    explicit ScyllaDesignEditor(QJsonObject b,QWidget* parent=nullptr):QDialog(parent),original_(b){
        setWindowTitle("Edit saved voice conditioning");
        setObjectName("scylla_design_editor");
        auto* outer=new QVBoxLayout(this);
        auto* grid=new QGridLayout;outer->addLayout(grid);
        auto ps=b.value("parents").toArray();
        const bool legacy=ps.isEmpty();
        if(legacy)ps={b.value("a"),b.value("b")};
        auto linked=legacy?pair(b.value("weight").toDouble()):b.value("weights").toArray();
        grid->addWidget(new QLabel("Parent count"),0,0);
        count_=new QComboBox;count_->setObjectName("scylla_edit_count");count_->addItems({"2","3","4"});
        count_->setCurrentText(QString::number(ps.size()));grid->addWidget(count_,0,1);
        grid->addWidget(new QLabel("Parent"),1,0);
        grid->addWidget(new QLabel("Linked"),1,1);
        for(int a=1;a<4;++a){
            overrides_[a-1]=new QCheckBox(QString::fromLatin1(axis(a)));
            overrides_[a-1]->setChecked(b.contains(axis(a)));
            overrides_[a-1]->setObjectName(QString("scylla_edit_override_%1").arg(a));
            grid->addWidget(overrides_[a-1],1,a+1);
            connect(overrides_[a-1],&QCheckBox::toggled,this,[this]{refresh();});
        }
        QSet<QString> used;
        for(const auto& v:ps)used.insert(v.toString());
        for(int i=0;i<4;++i){
            parents_[i]=new QComboBox;
            parents_[i]->setObjectName(QString("scylla_edit_parent_%1").arg(i));
            for(auto v:stts::ScyllaVoices)parents_[i]->addItem(v.label,v.id);
            QString voice;
            if(i<ps.size())voice=ps[i].toString();
            else for(auto v:stts::ScyllaVoices)if(!used.contains(v.id)){voice=v.id;used.insert(voice);break;}
            parents_[i]->setCurrentIndex(parents_[i]->findData(voice));grid->addWidget(parents_[i],i+2,0);
            for(int a=0;a<4;++a){
                auto w=a==0||!b.contains(axis(a))?linked:legacy?pair(b.value(axis(a)).toDouble()):b.value(axis(a)).toArray();
                auto* field=new QLineEdit(QString::number(i<w.size()?w[i].toDouble():0.,'g',17));
                values_[a][i]=field;field->setObjectName(QString("scylla_edit_weight_%1_%2").arg(a).arg(i));
                field->setMaximumWidth(112);grid->addWidget(field,i+2,a+1);
            }
        }
        auto* hint=new QLabel("Enter nonnegative relative weights. Each enabled group is normalized to 100%. Unchecked groups inherit Linked. A new collection snapshot is saved; existing source references remain unchanged.");
        hint->setWordWrap(true);outer->addWidget(hint);
        error_=new QLabel;error_->setObjectName("scylla_edit_error");error_->setWordWrap(true);outer->addWidget(error_);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
        outer->addWidget(buttons);connect(buttons,&QDialogButtonBox::accepted,this,&ScyllaDesignEditor::accept);
        connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
        connect(count_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{refresh();});
        refresh();
    }
    QJsonObject design()const{return result_;}
    void accept()override{
        const int n=count_->currentText().toInt();
        QJsonArray ps;QSet<QString> used;
        for(int i=0;i<n;++i){
            const auto p=parents_[i]->currentData().toString();
            if(p.isEmpty()||used.contains(p)){error_->setText("Choose distinct trained parents.");return;}
            used.insert(p);ps.append(p);
        }
        bool ok=true;
        auto linked=vector(0,n,ok);
        QJsonObject b{{"name",original_.value("name")},{"parents",ps},{"weights",linked}};
        for(int a=1;a<4&&ok;++a)if(overrides_[a-1]->isChecked())b[axis(a)]=vector(a,n,ok);
        if(!ok){error_->setText("Each enabled group needs finite, nonnegative weights with a positive sum.");return;}
        // Preserve the legacy scalar recipe when editing a two-parent legacy design.
        if(n==2&&!original_.contains("parents")){
            QJsonObject legacy{{"name",b.value("name")},{"a",ps[0]},{"b",ps[1]},{"weight",linked[1]}};
            for(int a=1;a<4;++a)if(b.contains(axis(a)))legacy[axis(a)]=b.value(axis(a)).toArray()[1];
            b=legacy;
        }
        result_=b;QDialog::accept();
    }
};
