/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiAbstract.h"

#include <File.h>
#include <LocaleRoster.h>
#include <Message.h>
#include <Messenger.h>
#include <Node.h>
#include <fs_attr.h>

#include <sen/Sen.h>
#include <sen/SenAttributes.h>
#include <sen/SenMessages.h>
#include <sen/SenOntoCore.h>
#include <sen/SenTrash.h>

#include <string.h>

namespace shoji {

namespace {

/** an abstract is a few hundred words: more of a file is not shown in a field */
const size_t kMaxShownBytes = 8000;


BString
DescriptionsAttribute()
{
    BString type(sen::onto::core::mime::kDescription);
    type.RemoveFirst("relation/");
    BString attribute(sen::attr::kRelationPrefix);
    attribute << type;
    return attribute;
}


/** a property of the relation, wherever the server kept it in the item (the item itself, or its properties) */
BString
PropertyOf(const BMessage& item, const char* property)
{
    const char* value = NULL;
    if (item.FindString(property, &value) == B_OK && value != NULL)
        return value;
    char* name;
    type_code type;
    for (int32 i = 0; item.GetInfo(B_MESSAGE_TYPE, i, &name, &type) == B_OK; i++) {
        BMessage inner;
        if (item.FindMessage(name, &inner) == B_OK && inner.FindString(property, &value) == B_OK && value != NULL)
            return value;
    }
    return BString();
}


/** how much the user wants this language: the lower the better */
int32
RankOf(const BString& language, const BMessage& preferred)
{
    const char* wanted;
    int32 i = 0;
    for (; preferred.FindString("language", i, &wanted) == B_OK; i++) {
        // (en and en_US, de and de_AT are one language here)
        if (language.Length() >= 2 && strncasecmp(language.String(), wanted, 2) == 0)
            return i;
    }
    return i;
}

}	// namespace


bool
IsDescriptionsAttribute(const char* attribute)
{
    return attribute != NULL && DescriptionsAttribute() == attribute;
}


bool
FindAbstract(const entry_ref& work, entry_ref* abstract)
{
    BNode node(&work);
    const BString attribute = DescriptionsAttribute();
    attr_info info;
    if (node.InitCheck() != B_OK || node.GetAttrInfo(attribute.String(), &info) != B_OK || info.size <= 0)
        return false;

    char* buffer = new char[info.size];
    BMessage relations;
    const bool read = node.ReadAttr(attribute.String(), info.type, 0, buffer, info.size) == info.size && relations.Unflatten(buffer) == B_OK;
    delete[] buffer;

    BMessage preferred;
    BLocaleRoster::Default()->GetPreferredLanguages(&preferred);

    bool found = false;
    int32 best = 0;
    char* targetId;
    type_code type;
    int32 count;
    for (int32 i = 0; read && relations.GetInfo(B_MESSAGE_TYPE, i, &targetId, &type, &count) == B_OK; i++) {
        for (int32 j = 0; j < count; j++) {
            BMessage item;
            if (relations.FindMessage(targetId, j, &item) != B_OK || PropertyOf(item, sen::onto::core::attr::kRelDescriptionKind) != "abstract")
                continue;
            const int32 rank = RankOf(PropertyOf(item, sen::onto::core::attr::kRelLanguage), preferred);
            if (found && rank >= best)
                continue;
            BMessage ask(sen::cmd::kQueryRefForId), reply;
            ask.AddString(sen::attr::kId, targetId);
            entry_ref ref;
            if (BMessenger(sen::kServerSignature).SendMessage(&ask, &reply, 5000000, 5000000) != B_OK || reply.FindRef("ref", &ref) != B_OK
                    || !BEntry(&ref).Exists() || sen::trash::IsInTrash(ref))
                continue;
            *abstract = ref;
            best = rank;
            found = true;
        }
    }
    return found;
}


BString
ReadAbstract(const entry_ref& work)
{
    BString text;
    entry_ref abstract;
    if (FindAbstract(work, &abstract)) {
        BFile file(&abstract, B_READ_ONLY);
        char* buffer = text.LockBuffer(kMaxShownBytes);
        const ssize_t size = file.InitCheck() == B_OK ? file.Read(buffer, kMaxShownBytes) : 0;
        text.UnlockBuffer(size > 0 ? size : 0);
        // (cut between characters, not inside one)
        if (size == static_cast<ssize_t>(kMaxShownBytes)) {
            int32 end = text.Length() - 1;
            while (end > 0 && (text[end] & 0xc0) == 0x80)
                end--;
            text.Truncate(end);
        }
    } else {
        BNode node(&work);
        node.ReadAttrString("dc:description", &text);
    }
    text.ReplaceAll("\r", "");
    text.ReplaceAll('\n', ' ');
    text.ReplaceAll('\t', ' ');
    text.Trim();
    return text;
}

}	// namespace shoji
