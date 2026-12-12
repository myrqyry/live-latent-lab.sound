// SPDX-License-Identifier: GPL-3.0-or-later
#include "framework/gpu-init-admission.hpp"
#include "../tools/moshi-worker/pair-lease.hpp"
#include <cassert>
#include <cstdio>
#include <sys/wait.h>
int main(){
    char dir[]="/tmp/moshi-pair-lease.XXXXXX";
    assert(mkdtemp(dir));
    assert(setenv("LLL_GPU_INIT_LOCK_DIR",dir,1)==0);
    const std::string file=std::string(dir)+"/lll-gpu-audio-pressure-v1.lock";
    int owner=open(file.c_str(),O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600);
    assert(owner>=0);
    assert(!moshi_worker::inherit_pair_pressure(owner));
    assert(flock(owner,LOCK_SH|LOCK_NB)==0);
    assert(!moshi_worker::inherit_pair_pressure(owner));
    assert(flock(owner,LOCK_EX|LOCK_NB)==0);
    int separate=open(file.c_str(),O_RDWR|O_CLOEXEC|O_NOFOLLOW);
    assert(separate>=0);
    assert(!moshi_worker::inherit_pair_pressure(separate));
    close(separate);
    assert(!moshi_worker::inherit_pair_pressure(-1));
    int unrelated=open("/dev/null",O_RDONLY|O_CLOEXEC);
    assert(!moshi_worker::inherit_pair_pressure(unrelated));close(unrelated);
    int ready[2],done[2];assert(pipe(ready)==0&&pipe(done)==0);
    pid_t pid=fork();assert(pid>=0);
    if(pid==0){
        close(ready[0]);close(done[1]);
        assert(moshi_worker::inherit_pair_pressure(owner));
        assert(write(ready[1],"R",1)==1);
        char x;assert(read(done[0],&x,1)==1);
        close(owner);_exit(0);
    }
    close(ready[1]);close(done[0]);char x;
    assert(read(ready[0],&x,1)==1);close(ready[0]);
    close(owner);
    lll_gpu_init::Lease observer,writer;
    assert(observer.try_pressure(true)==lll_gpu_init::Admission::busy);
    assert(writer.try_pressure()==lll_gpu_init::Admission::busy);
    assert(write(done[1],"D",1)==1);close(done[1]);
    int status=0;assert(waitpid(pid,&status,0)==pid&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
    assert(writer.try_pressure()==lll_gpu_init::Admission::acquired);writer.release();
    assert(unlink(file.c_str())==0&&rmdir(dir)==0);
    puts("MOSHI_PAIR_LEASE_PASS=1");
}
