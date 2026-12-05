#include "framework/dac44-transport.hpp"
#include <cstdio>
#include <unistd.h>
using namespace sound_dac44;
using namespace std::chrono_literals;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %s\n",#x);return 1;}}while(false)
int main(){
 int f[2];CHECK(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,f)==0);
 char data[4]{};
 auto never=[](){return TransferCode::ok;};
 auto read=[&](auto cancel){return transfer_exact(f[0],data,sizeof data,false,TransportClock::now()+25ms,cancel);};
 CHECK(send(f[1],"abcd",4,0)==4);
 auto r=read(never);CHECK(r.code==TransferCode::ok&&r.bytes==4);
 r=read(never);CHECK(r.code==TransferCode::deadline&&r.bytes==0);
 CHECK(send(f[1],"xy",2,0)==2);
 r=read(never);CHECK(r.code==TransferCode::deadline&&r.bytes==2);
 r=read([]{return TransferCode::cancelled;});CHECK(r.code==TransferCode::cancelled);
 r=read([]{return TransferCode::pipeline_failed;});CHECK(r.code==TransferCode::pipeline_failed);
 CHECK(send(f[1],"ab",2,0)==2);close(f[1]);
 r=read(never);CHECK(r.code==TransferCode::peer_closed&&r.bytes==2);
 close(f[0]);
 r=read(never);CHECK(r.code==TransferCode::io_error);
 Reply reply{magic,7,0,live_window};
 CHECK(reply_error(reply,7)==nullptr);
 reply.sequence=8;CHECK(std::string_view(reply_error(reply,7))=="reply_sequence");
 reply.sequence=7;reply.status=1;CHECK(std::string_view(reply_error(reply,7))=="reply_status");
 reply.status=0;reply.frames=1;CHECK(std::string_view(reply_error(reply,7))=="reply_frames");
 reply.frames=live_window;reply.magic=0;CHECK(std::string_view(reply_error(reply,7))=="reply_magic");
 puts("DAC44_TRANSPORT_PASS");
}
