// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#include "../kernel/net/web.h"
#include <cassert>
#include <initializer_list>
#include <cstring>
#include <cstdio>

int main() {
    web::Address addr{};
    assert(web::parse("http://Example.org:8080/a?q=b#here",addr));
    assert(!std::strcmp(addr.host,"example.org") && !std::strcmp(addr.path,"/a?q=b") && addr.port==8080);
    assert(web::parse("https://Example.org/x",addr) && addr.tls && addr.port==443 && !strcmp(addr.host,"example.org"));
    for(const char* url: {"ftp://site", "http://host:65536/", "http://h/\r\nX:1", "http://u@h", "http://:80/"})
        assert(!web::parse(url,addr));
    char ok[]="HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n\r\n<head>ignored</head><h1>A &amp; B</h1><p>Čau <a href='next'>dál</a></p><script>hidden</script>";
    web::Page page{};
    assert(web::decode(ok,std::strlen(ok),"http://site/docs/start",page));
    assert(std::strstr(page.text,"A & B") && std::strstr(page.text,"Čau dál"));
    assert(!std::strstr(page.text,"hidden") && !std::strstr(page.text,"ignored"));
    assert(page.count==1 && !std::strcmp(page.links[0],"http://site/docs/next"));
    char short_body[]="HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\ncat";
    char chunked[]="HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n";
    assert(!web::decode(short_body,std::strlen(short_body),"http://site",page));
    assert(!web::decode(chunked,std::strlen(chunked),"http://site",page));
    std::puts("PASS: URL validation, bounded HTTP reader, UTF-8, links and unsupported responses");
}
