/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiAccounts.h"

#include <Messenger.h>
#include <Node.h>
#include <NodeInfo.h>
#include <Url.h>
#include <fs_attr.h>

#include <sen/Sen.h>
#include <sen/SenAttributes.h>
#include <sen/SenMessages.h>
#include <sen/SenOntoPeople.h>

#include <ctype.h>
#include <string.h>

namespace shoji {

BString
AccountsAttribute()
{
    BString type(sen::onto::people::mime::kHoldsAccount);
    type.RemoveFirst("relation/");
    BString attribute(sen::attr::kRelationPrefix);
    attribute << type;
    return attribute;
}


bool
IsAccountsAttribute(const char* attribute)
{
    return attribute != NULL && AccountsAttribute() == attribute;
}


static BString
ReadString(BNode& node, const char* attribute)
{
    BString value;
    node.ReadAttrString(attribute, &value);
    return value;
}


void
ReadAccounts(const entry_ref& person, float iconSize, std::vector<AccountEntry>* accounts)
{
    BNode node(&person);
    const BString attribute = AccountsAttribute();
    attr_info info;
    if (node.InitCheck() != B_OK || node.GetAttrInfo(attribute.String(), &info) != B_OK || info.size <= 0)
        return;

    char* buffer = new char[info.size];
    BMessage relations;
    const bool read = node.ReadAttr(attribute.String(), info.type, 0, buffer, info.size) == info.size && relations.Unflatten(buffer) == B_OK;
    delete[] buffer;

    char* targetId;
    type_code type;
    int32 count;
    for (int32 i = 0; read && relations.GetInfo(B_MESSAGE_TYPE, i, &targetId, &type, &count) == B_OK; i++) {
        BMessage ask(sen::cmd::kQueryRefForId), reply;
        ask.AddString(sen::attr::kId, targetId);
        entry_ref ref;
        if (BMessenger(sen::kServerSignature).SendMessage(&ask, &reply, 5000000, 5000000) != B_OK || reply.FindRef("ref", &ref) != B_OK)
            continue;
        BNode accountNode(&ref);
        if (accountNode.InitCheck() != B_OK)
            continue;
        AccountEntry entry;
        entry.name = ReadString(accountNode, sen::onto::people::attr::kAccountName);
        if (entry.name.IsEmpty())
            entry.name = ref.name;
        entry.service = ReadString(accountNode, sen::onto::people::attr::kAccountService);
        entry.profile = ReadString(accountNode, sen::onto::people::attr::kAccountProfile);
        entry.id = targetId;
        entry.file = ref;
        // (the icon of the file: its own, the logo of the service, if it has one, else the one of the type)
        entry.icon = new BBitmap(BRect(0, 0, iconSize - 1, iconSize - 1), B_RGBA32);
        if (BNodeInfo::GetTrackerIcon(&ref, entry.icon, (icon_size)(int)iconSize) != B_OK) {
            delete entry.icon;
            entry.icon = NULL;
        }
        accounts->push_back(entry);
    }
}


BString
ServiceLabel(const char* serviceHomepage)
{
    BUrl url(serviceHomepage, true);
    BString host = url.IsValid() ? url.Host() : BString(serviceHomepage);
    host.ToLower();
    if (host.StartsWith("www."))
        host.Remove(0, 4);
    if (host == "bsky.app" || host == "bsky.social")
        return "Bluesky";
    if (host == "github.com")
        return "GitHub";
    if (host == "x.com" || host == "twitter.com")
        return "X";
    if (host == "matrix.org" || host == "matrix.to")
        return "Matrix";
    return host;
}


namespace {

BString HostOf(const char* address)
{
    BUrl url(address, true);
    BString host = url.IsValid() ? url.Host() : BString();
    host.ToLower();
    if (host.StartsWith("www.") || host.StartsWith("mobile."))
        host.Remove(0, host.FindFirst('.') + 1);
    return host;
}

bool AllOf(const BString& text, const char* allowed, int32 maxLength)
{
    if (text.IsEmpty() || text.Length() > maxLength)
        return false;
    for (int32 i = 0; i < text.Length(); i++) {
        const char c = text[i];
        if (!isalnum((unsigned char)c) && strchr(allowed, c) == NULL)
            return false;
    }
    return true;
}

// alice.bsky.social, sen-labs.org: labels of letters, digits and hyphens, at least two
bool IsDomain(const BString& text)
{
    if (text.FindFirst('.') < 0 || !AllOf(text, ".-", 253) || text.StartsWith(".") || text.EndsWith(".") || text.FindFirst("..") >= 0)
        return false;
    return true;
}

}   // namespace


bool
HandleFitsService(const char* handle, const char* serviceHomepage)
{
    BString name(handle != NULL ? handle : "");
    name.Trim();
    const BString service = HostOf(serviceHomepage != NULL ? serviceHomepage : "");
    if (name.IsEmpty() || service.IsEmpty())
        return true;

    // the address of a profile (also without its scheme: x.com/alice) is one of the service if its host is the service's
    BString address(name);
    if (address.FindFirst("://") < 0 && address.FindFirst('/') > 0 && address[0] != '@')
        address.Prepend("https://");
    if (address.FindFirst("://") > 0) {
        const BString host = HostOf(address.String());
        if (service == "x.com" && host == "twitter.com")
            return true;
        if (service == "matrix.org" && host == "matrix.to")
            return true;
        return host == service;
    }

    const bool matrixId = name.StartsWith("@") && name.FindFirst(':') > 1 && name.FindFirst(' ') < 0;
    if (service == "matrix.org")
        return matrixId;
    if (matrixId)
        return false;

    BString plain(name);
    if (plain.StartsWith("@"))
        plain.Remove(0, 1);
    const int32 at = plain.FindFirst('@');
    if (service == "github.com")
        return at < 0 && AllOf(plain, "-", 39) && !plain.StartsWith("-") && !plain.EndsWith("-") && plain.FindFirst("--") < 0;
    if (service == "x.com" || service == "twitter.com")
        return at < 0 && AllOf(plain, "_", 15);
    if (service == "bsky.app" || service == "bsky.social")
        return at < 0 && IsDomain(plain);

    // a server of the Fediverse (or another service): a name there, or the handle of an account on that server
    if (at >= 0) {
        BString server;
        plain.CopyInto(server, at + 1, plain.Length() - at - 1);
        server.ToLower();
        BString user;
        plain.CopyInto(user, 0, at);
        return server == service && AllOf(user, "_.-", 64);
    }
    return AllOf(plain, "_.-", 64);
}


status_t
RemoveAccount(const entry_ref& person, const char* accountId)
{
    BMessage remove(sen::cmd::kRelationRemove);
    remove.AddRef(sen::key::kSourceRef, &person);
    remove.AddString(sen::key::kRelationType, sen::onto::people::mime::kHoldsAccount);
    remove.AddString(sen::key::kTargetId, accountId);
    BMessage reply;
    status_t result = BMessenger(sen::kServerSignature).SendMessage(&remove, &reply, 5000000, 5000000);
    if (result != B_OK)
        return result;
    int32 status = B_OK;
    if (reply.FindInt32("result", &status) == B_OK && status != B_OK)
        return status;
    return B_OK;
}

}	// namespace shoji
