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
