#pragma once
// Module-local native inference service. Never call from OBS realtime paths.
// The worker alone owns model lifetime. Bounded FIFO, no detached threads.
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace sound_translation {
struct Request { std::string model,device,source,target,text,backend="m2m100"; };
struct Result { std::string status,text,error; };
struct Ticket {
    std::future<Result> result;
    std::shared_ptr<std::atomic<bool>> cancelled;
    Ticket(std::future<Result> f,std::shared_ptr<std::atomic<bool>> c):result(std::move(f)),cancelled(std::move(c)){}
    Ticket(Ticket&&)=default;
    Ticket& operator=(Ticket&& b){if(this!=&b){cancel();result=std::move(b.result);cancelled=std::move(b.cancelled);}return *this;}
    Ticket(const Ticket&)=delete;
    Ticket& operator=(const Ticket&)=delete;
    ~Ticket(){cancel();}
    void cancel(){if(cancelled)cancelled->store(true);}
};
template<class Engine> class Worker {
    struct Job {
        Request request;
        std::shared_ptr<std::atomic<bool>> cancelled;
        std::promise<Result> result;
    };
public:
    explicit Worker(size_t capacity=8,std::chrono::milliseconds idle=std::chrono::seconds(30)):
        capacity_(capacity),idle_(idle),thread_([this]{run();}){}
    Worker(const Worker&)=delete;
    Worker& operator=(const Worker&)=delete;
    ~Worker(){
        {std::lock_guard lock(mutex_);stopping_=true;for(auto& j:queue_)j.cancelled->store(true);}
        cv_.notify_one();if(thread_.joinable())thread_.join();
    }
    std::optional<Ticket> submit(Request r){
        if(r.model.empty()||r.model.size()>4096||r.text.empty()||r.text.size()>8192||
           r.source.size()>3||r.target.size()>3||(r.device!="cpu"&&r.device!="cuda"))return {};
        std::lock_guard lock(mutex_);
        if(stopping_||queue_.size()>=capacity_)return {};
        Job j{std::move(r),std::make_shared<std::atomic<bool>>(false),{}};
        Ticket t{j.result.get_future(),j.cancelled};
        queue_.push_back(std::move(j));cv_.notify_one();return t;
    }
private:
    void run(){
        Engine engine;
        std::string model,device,backend;
        for(;;){
            Job j;
            {
                std::unique_lock lock(mutex_);
                if(queue_.empty()&&!stopping_){
                    if(model.empty())cv_.wait(lock,[&]{return stopping_||!queue_.empty();});
                    else if(!cv_.wait_for(lock,idle_,[&]{return stopping_||!queue_.empty();})){
                        lock.unlock();engine.close();model.clear();device.clear();backend.clear();continue;
                    }
                }
                if(stopping_&&queue_.empty())break;
                j=std::move(queue_.front());queue_.pop_front();
            }
            Result r;
            try{
                if(j.cancelled->load())r.status="cancelled";
                else{
                    const auto& q=j.request;
                    if(model!=q.model||device!=q.device||backend!=q.backend){
                        model.clear();device.clear();backend.clear();
                        if(engine.open(q.model,q.device,q.backend,r.error)){model=q.model;device=q.device;backend=q.backend;}
                        else r.status="model_error";
                    }
                    if(r.status.empty()&&!j.cancelled->load())
                        r.status=engine.translate(q.text,q.source,q.target,r.text,r.error)?"ready":"inference_error";
                }
            }catch(const std::exception& e){r.status="worker_error";r.error=e.what();model.clear();device.clear();backend.clear();}
            catch(...){r.status="worker_error";model.clear();device.clear();backend.clear();}
            if(j.cancelled->load())r={"cancelled",{},{}};
            j.result.set_value(std::move(r));
        }
        engine.close();
    }
    const size_t capacity_;
    const std::chrono::milliseconds idle_;
    std::mutex mutex_;std::condition_variable cv_;std::deque<Job> queue_;
    bool stopping_=false;std::thread thread_;
};
}
