// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "lib/enoa.h"

using namespace enoa;

namespace {
template<unsigned N>
bool reply(int fd, const char (&s)[N]) { return write_all(fd,s,N-1)==N-1; }

void serve(int fd, const char* path) {
    char request[2048];
    unsigned used=0;
    while (used+1<sizeof(request)) {
        long n=read(fd,request+used,sizeof(request)-1-used);
        if(n<=0) return;
        used+=n; request[used]=0;
        bool complete=false;
        for(unsigned i=3;i<used;i++)
            if(request[i-3]=='\r' && request[i-2]=='\n' && request[i-1]=='\r' && request[i]=='\n') complete=true;
        if(!complete) continue;
        const char prefix[]="GET / HTTP/1.";
        unsigned i=0;
        while(prefix[i] && prefix[i]==request[i]) ++i;
        if(prefix[i]) { reply(fd,"HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n"); return; }
        int file=open(path);
        if(file<0) { reply(fd,"HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n"); return; }
        if(reply(fd,"HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"))
            while((n=read(file,request,sizeof(request)))>0 && write_all(fd,request,n)==n) {}
        close(file);
        return;
    }
    reply(fd,"HTTP/1.0 400 Bad Request\r\nContent-Length: 0\r\n\r\n");
}
}

int main() {
    const char* path=args();
    if(*path!='/') { print("preview /path/to/index.html\n"); return 1; }
    int listener=net_listen(8080);
    if(listener<0) { print("preview: cannot listen on 127.0.0.1:8080\n"); return 1; }
    print("preview: listening on 127.0.0.1:8080\n");
    for(;;) {
        int client=net_accept(listener);
        if(client<0) break;
        serve(client,path); close(client);
    }
    close(listener); return 0;
}
