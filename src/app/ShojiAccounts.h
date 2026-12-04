/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Bitmap.h>
#include <Entry.h>
#include <String.h>

#include <vector>

/**
 * The accounts that a person holds (the Account relation, foaf:holdsAccount, stored at the person): read from the relation attribute of the file, the Account files
 * resolved by the SEN server. Robin makes and relates new ones; removing one removes the relation (the Account file stays beside the person, and is taken again
 * when the same account is added).
 */
namespace shoji {

struct AccountEntry {
    AccountEntry() : icon(NULL) {}

    BString     name;       // the handle (foaf:accountName), else the name of the file
    BString     service;    // the home page of the service (foaf:accountServiceHomepage)
    BString     profile;    // the page of the account (foaf:accountProfilePage)
    BString     id;         // the SEN:ID of the Account file (the key of the relation)
    entry_ref   file;
    BBitmap*    icon;       // the icon of the file (the logo of the service), owned by the one who reads; NULL if there is none
};

/** `SEN:REL:x-vnd.sen-labs.relation.person.account`: the attribute of the person that has the relations */
BString     AccountsAttribute();
/** whether a change of this attribute of the person changes the accounts */
bool        IsAccountsAttribute(const char* attribute);

/** the accounts of the person, with their icons of @p iconSize pixels */
void        ReadAccounts(const entry_ref& person, float iconSize, std::vector<AccountEntry>* accounts);

/** the name of a service for people: Bluesky, GitHub, X, Matrix, else the host of its home page */
BString     ServiceLabel(const char* serviceHomepage);

/**
 * Whether @p handle looks like an account name of the service with the home page @p serviceHomepage: a login of GitHub (letters, digits, single hyphens, at most 39) or X (letters,
 * digits, underscores, at most 15), a domain on Bluesky, a Matrix ID on Matrix, a name or `@name@server` on a server of the Fediverse; the address of a profile fits if its host is the
 * service's. True when there is nothing to check (no handle, no service, a service that is not known). Only a warning is given on that: the service that the user chose is kept.
 */
bool        HandleFitsService(const char* handle, const char* serviceHomepage);

/** removes the relation of the person to the account (the Account file stays) */
status_t    RemoveAccount(const entry_ref& person, const char* accountId);

}	// namespace shoji
