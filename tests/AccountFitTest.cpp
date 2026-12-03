/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */

// Whether a handle looks like one of the service of its account (shoji::HandleFitsService: the warning of the Account form). Build and run on Haiku:
//   g++ -std=c++20 -Isrc/app -I/boot/home/config/non-packaged/develop/headers tests/AccountFitTest.cpp src/app/ShojiAccounts.cpp -o /tmp/account-fit-test -lbe -lbnetapi && /tmp/account-fit-test

#include "ShojiAccounts.h"

#include <stdio.h>

static int sChecks = 0;
static int sFailures = 0;

#define CHECK(condition) \
    do { \
        sChecks++; \
        if (!(condition)) { \
            sFailures++; \
            fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #condition); \
        } \
    } while (false)

int main()
{
    using shoji::HandleFitsService;

    // nothing to check
    CHECK(HandleFitsService("", "https://github.com"));
    CHECK(HandleFitsService("alice", ""));

    // GitHub: letters, digits, single hyphens, at most 39
    CHECK(HandleFitsService("grexe", "https://github.com"));
    CHECK(HandleFitsService("@sen-labs", "https://github.com/"));
    CHECK(!HandleFitsService("senauer.ro", "https://github.com"));
    CHECK(!HandleFitsService("-alice", "https://github.com"));
    CHECK(!HandleFitsService("a--b", "https://github.com"));
    CHECK(!HandleFitsService("@alice@mastodon.social", "https://github.com"));
    CHECK(!HandleFitsService("two words", "https://github.com"));

    // X: letters, digits, underscores, at most 15
    CHECK(HandleFitsService("@grexe", "https://x.com"));
    CHECK(HandleFitsService("alice_smith", "https://twitter.com"));
    CHECK(!HandleFitsService("alice-smith", "https://x.com"));
    CHECK(!HandleFitsService("a_very_long_name_here", "https://x.com"));

    // Bluesky: a domain
    CHECK(HandleFitsService("senauer.ro", "https://bsky.app"));
    CHECK(HandleFitsService("@alice.bsky.social", "https://bsky.app"));
    CHECK(!HandleFitsService("grexe", "https://bsky.app"));
    CHECK(!HandleFitsService("@alice:matrix.org", "https://bsky.app"));

    // Matrix: a Matrix ID
    CHECK(HandleFitsService("@alice:matrix.org", "https://matrix.org"));
    CHECK(!HandleFitsService("alice", "https://matrix.org"));

    // a server of the Fediverse: a name, or a handle on that server
    CHECK(HandleFitsService("alice", "https://mastodon.social"));
    CHECK(HandleFitsService("@alice@mastodon.social", "https://mastodon.social"));
    CHECK(!HandleFitsService("@alice@fosstodon.org", "https://mastodon.social"));

    // the address of a profile: its host is the service's
    CHECK(HandleFitsService("https://github.com/grexe", "https://github.com"));
    CHECK(HandleFitsService("x.com/alice", "https://x.com"));
    CHECK(HandleFitsService("https://twitter.com/alice", "https://x.com"));
    CHECK(!HandleFitsService("x.com/alice", "https://github.com"));

    printf("%d checks, %d failed\n", sChecks, sFailures);
    return sFailures == 0 ? 0 : 1;
}
