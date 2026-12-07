// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#pragma once
#include <stddef.h>

namespace web {
constexpr unsigned url_size=256, page_size=16384;
struct Address { char host[128], path[url_size]; unsigned port; bool tls; };
struct Page { char text[page_size]; char links[12][url_size]; unsigned count; };
bool parse(const char* url, Address& result);
bool decode(char* response,size_t bytes,const char* url,Page& page);
}
