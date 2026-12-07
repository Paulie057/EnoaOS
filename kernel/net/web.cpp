// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#include "web.h"
#include "../lib/string.h"

namespace {
char lower(char c) { return c>='A'&&c<='Z'?c+32:c; }
bool equal(const char* p,size_t n,const char* word) {
    if(strlen(word)!=n) return false;
    for(size_t i=0;i<n;++i) if(lower(p[i])!=word[i]) return false;
    return true;
}
bool blank(char c) { return c==' '||c=='\t'||c=='\n'||c=='\r'; }
bool fail(web::Page& p,const char* message) {
    p.count=0; memcpy(p.text,message,strlen(message)+1); return false;
}
void link(web::Page& p,const char* url,const char* begin,const char* end) {
    if(p.count==12 || begin==end || *begin=='#') return;
    size_t base=0,n=end-begin;
    size_t scheme=!strncmp(url,"https://",8)?8:7;          // length of "http://" or "https://"
    if((n>=7 && !strncmp(begin,"http://",7)) || (n>=8 && !strncmp(begin,"https://",8))) base=0;
    else if(*begin=='/' && n>1 && begin[1]=='/') base=scheme-2;
    else {
        const char* authority=url+scheme;
        while(*authority && *authority!='/') ++authority;
        base=authority-url;
        if(*begin!='/') {
            for(const char* t=authority;*t&&*t!='?'&&*t!='#';++t) if(*t=='/') base=t-url+1;
            for(const char* t=begin;t<end && *t!='/';++t) if(*t==':') return;
        }
    }
    char* out=p.links[p.count];
    bool slash=base && url[base-1]!='/' && *begin!='/' && base!=scheme-2;
    if(base+slash+n>=web::url_size) return;
    memcpy(out,url,base); if(slash) out[base++]='/';
    memcpy(out+base,begin,n); out[base+n]=0;
    web::Address addr{};
    if(web::parse(out,addr)) ++p.count;
}
}

bool web::parse(const char* url,Address& a) {
    bool secure=!strncmp(url,"https://",8);
    if((!secure && strncmp(url,"http://",7)) || strlen(url)>=url_size) return false;
    for(const char* t=url;*t;t++) if((unsigned char)*t<=32 || (unsigned char)*t>=127 || *t=='\\') return false;
    const char* t=url+(secure?8:7); unsigned n=0; a.tls=secure;
    for(;*t && *t!='/' && *t!=':' && *t!='?' && *t!='#';++t) {
        char c=lower(*t);
        if(n+1>=sizeof(a.host) || !((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='-')) return false;
        a.host[n++]=c;
    }
    if(!n) return false;
    a.host[n]=0; a.port=secure?443:80;
    if(*t==':') {
        a.port=0; ++t;
        while(*t>='0'&&*t<='9') { a.port=a.port*10+(*t++-'0'); if(a.port>65535) return false; }
        if(!a.port) return false;
    }
    if(*t && *t!='/' && *t!='?' && *t!='#') return false;
    n=0; if(*t!='/') a.path[n++]='/';
    while(*t && *t!='#') a.path[n++]=*t++;
    a.path[n]=0; return true;
}

bool web::decode(char* response,size_t bytes,const char* url,Page& page) {
    page.count=0;
    // The caller supplies one spare byte after the response.
    response[bytes]=0;
    if(strlen(response)!=bytes) return fail(page,"Binární obsah nelze zobrazit.");
    char* body=response;
    while(*body && strncmp(body,"\r\n\r\n",4)) ++body;
    if(!*body || bytes<12 || strncmp(response,"HTTP/1.",7) || response[8]!=' ')
        return fail(page,"Neplatná odpověď HTTP.");
    if(response[9]!='2') {
        if(response[9]=='3') return fail(page,"Server požaduje přesměrování.");
        return fail(page,"Server stránku neposkytl.");
    }
    bool html=false; size_t length=0; bool has_length=false;
    for(char* line=response;line<body;) {
        char* end=line; while(end<body && *end!='\r') ++end;
        char* colon=line; while(colon<end && *colon!=':') ++colon;
        char* value=colon<end?colon+1:end;
        while(value<end && blank(*value)) ++value;
        char* token=value; while(token<end && *token!=';' && !blank(*token)) ++token;
        if(equal(line,colon-line,"content-type")) {
            html=equal(value,token-value,"text/html");
            if(!html && !equal(value,token-value,"text/plain")) return fail(page,"Tento typ souboru prohlížeč nepodporuje.");
        } else if(equal(line,colon-line,"content-encoding") || equal(line,colon-line,"transfer-encoding")) {
            if(!equal(value,token-value,"identity")) return fail(page,"Kódování přenosu není podporováno.");
        } else if(equal(line,colon-line,"content-length")) {
            if(has_length || value==token) return fail(page,"Neplatná délka stránky.");
            has_length=true;
            for(;value<token;++value) {
                if(*value<'0'||*value>'9'||length>bytes) return fail(page,"Neúplná stránka.");
                length=length*10+(*value-'0');
            }
        }
        line=end+2;
    }
    body+=4;
    if(has_length && length!=bytes-size_t(body-response)) return fail(page,"Neúplná stránka.");
    size_t used=0; bool whitespace=false; const char* hidden=nullptr;
    auto put=[&](char c) { if(used+1<sizeof(page.text)) page.text[used++]=c; };
    for(const char* s=body;*s;) {
        if(html && *s=='<') {
            const char* name=++s; bool closing=*name=='/'; if(closing) ++name;
            const char* stop=name; while(*stop && !blank(*stop) && *stop!='>' && *stop!='/') ++stop;
            const char* end=stop; char quote=0;
            while(*end && (*end!='>' || quote)) {
                if(quote && *end==quote) quote=0;
                else if(!quote && (*end=='\''||*end=='"')) quote=*end;
                ++end;
            }
            size_t n=stop-name;
            if(hidden) { if(closing && equal(name,n,hidden)) hidden=nullptr; }
            else if(!closing && equal(name,n,"script")) hidden="script";
            else if(!closing && equal(name,n,"style")) hidden="style";
            else if(!closing && equal(name,n,"head")) hidden="head";
            else if(!closing && equal(name,n,"a")) {
                for(const char* a=stop;a<end;++a) {
                    if(end-a<5 || !blank(*a) || !equal(a+1,4,"href")) continue;
                    const char* v=a+5; while(v<end && blank(*v)) ++v;
                    if(v==end || *v++!='=') continue;
                    while(v<end && blank(*v)) ++v;
                    char q=v<end && (*v=='\''||*v=='"')?*v++:0;
                    const char* e=v; while(e<end && (q?*e!=q:!blank(*e))) ++e;
                    link(page,url,v,e); break;
                }
            } else if(equal(name,n,"br")||equal(name,n,"p")||equal(name,n,"div")||equal(name,n,"li")||
                      (n==2 && lower(name[0])=='h' && name[1]>='1'&&name[1]<='6')) {
                if(used && page.text[used-1]!='\n') put('\n');
                whitespace=false;
            }
            s=*end?end+1:end; continue;
        }
        if(hidden) { ++s; continue; }
        if(html && blank(*s)) { whitespace=true; ++s; continue; }
        if(whitespace && used && page.text[used-1]!='\n') put(' ');
        whitespace=false;
        if(html && *s=='&') {
            struct Entity { const char* code; char c; };
            static constexpr Entity entities[]={{"&amp;",'&'},{"&lt;",'<'},{"&gt;",'>'},{"&quot;",'"'},{"&nbsp;",' '}};
            bool decoded=false;
            for(auto& e:entities) if(!strncmp(s,e.code,strlen(e.code))) {
                put(e.c); s+=strlen(e.code); decoded=true; break;
            }
            if(decoded) continue;
        }
        if((unsigned char)*s>=32 || *s=='\n') put(*s);
        else if(*s=='\t') put(' ');
        ++s;
    }
    page.text[used]=0;
    return true;
}
