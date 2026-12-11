// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Local user accounts stored in /etc/passwd:
//   name:salt(hex):hash(hex):role:home
// hash = SHA-256 stretched 10000x over salt + password.
namespace users {

constexpr int NAME_MAX = 31;

struct User {
    char name[NAME_MAX + 1];
    bool admin;
    char home[64];
};

int ensure_profile(const User& user);                // idempotent; retains legacy home paths
bool configured();                                   // /etc/passwd exists with >= 1 user
bool valid_name(const char* name);
int  add(const char* name, const char* password, bool admin);   // vfs error code
bool verify(const char* name, const char* password, User* out);
int  set_password(const char* name, const char* password);
int  list(User* out, int max);

const char* hostname();
int set_hostname(const char* name);

// session
void        login(const User& u);
void        logout();
const User* current();
}
