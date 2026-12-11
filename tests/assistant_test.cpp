// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/assistant_intent.h"
#include <cassert>
#include <cstdio>

int main(){
    using assistant::Intent;using assistant::classify;
    assert(classify("  Jakou mám VERZI?  ")==Intent::Version);
    assert(classify("Kolik mám volné paměti?")==Intent::Memory);
    assert(classify("STAV SÍTĚ")==Intent::Network);
    assert(classify("Otevři Studio!")==Intent::Studio);
    assert(classify("Jak dopadl build?")==Intent::Project);
    assert(classify("Otevři koš")==Intent::Trash);
    assert(classify("Přepni klávesnici na češtinu")==Intent::CzechKeyboard);
    assert(classify("ano")==Intent::Yes && classify("ne")==Intent::No);
    assert(classify("otevri soubory; rm /")==Intent::Unknown);
    assert(classify("smaz vse")==Intent::Unknown);
    assert(classify("verze\nrm /")==Intent::Unknown);
    char long_request[256];for(unsigned i=0;i<255;i++)long_request[i]='a';long_request[255]=0;
    assert(classify(long_request)==Intent::Unknown);
    std::puts("PASS: Czech Assistant intents, bounded input and unknown-action refusal");
}
