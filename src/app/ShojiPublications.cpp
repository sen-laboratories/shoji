/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiPublications.h"

#include <Messenger.h>
#include <Node.h>
#include <NodeInfo.h>
#include <fs_attr.h>

#include <sen/Sen.h>
#include <sen/SenAttributes.h>
#include <sen/SenMessages.h>
#include <sen/SenOntoPapers.h>

#include <string.h>

namespace shoji {

namespace {

/** the stage of the version, wherever the server kept it in the item of the relation (its properties, or the item itself) */
BString
StageOf(const BMessage& item)
{
    const char* stage = NULL;
    if (item.FindString(sen::onto::papers::attr::kRelVersionStage, &stage) == B_OK && stage != NULL)
        return stage;
    char* name;
    type_code type;
    for (int32 i = 0; item.GetInfo(B_MESSAGE_TYPE, i, &name, &type) == B_OK; i++) {
        BMessage inner;
        if (item.FindMessage(name, &inner) == B_OK && inner.FindString(sen::onto::papers::attr::kRelVersionStage, &stage) == B_OK && stage != NULL)
            return stage;
    }
    return BString();
}

}	// namespace


BString
PublicationsAttribute()
{
    BString type(sen::onto::papers::mime::kPublication);
    type.RemoveFirst("relation/");
    BString attribute(sen::attr::kRelationPrefix);
    attribute << type;
    return attribute;
}


bool
IsPublicationsAttribute(const char* attribute)
{
    return attribute != NULL && PublicationsAttribute() == attribute;
}


void
ReadPublications(const entry_ref& reference, float iconSize, std::vector<PublicationEntry>* publications)
{
    BNode node(&reference);
    const BString attribute = PublicationsAttribute();
    attr_info info;
    if (node.InitCheck() != B_OK || node.GetAttrInfo(attribute.String(), &info) != B_OK || info.size <= 0)
        return;

    char* buffer = new char[info.size];
    BMessage relations;
    const bool read = node.ReadAttr(attribute.String(), info.type, 0, buffer, info.size) == info.size && relations.Unflatten(buffer) == B_OK;
    delete[] buffer;

    char* targetId;
    type_code type;
    for (int32 i = 0; read && relations.GetInfo(B_MESSAGE_TYPE, i, &targetId, &type) == B_OK; i++) {
        BMessage ask(sen::cmd::kQueryRefForId), reply;
        ask.AddString(sen::attr::kId, targetId);
        entry_ref ref;
        if (BMessenger(sen::kServerSignature).SendMessage(&ask, &reply, 5000000, 5000000) != B_OK || reply.FindRef("ref", &ref) != B_OK)
            continue;
        PublicationEntry entry;
        entry.name = ref.name;
        entry.id = targetId;
        entry.file = ref;
        BMessage item;
        if (relations.FindMessage(targetId, &item) == B_OK)
            entry.stage = StageOf(item);
        entry.icon = new BBitmap(BRect(0, 0, iconSize - 1, iconSize - 1), B_RGBA32);
        if (BNodeInfo::GetTrackerIcon(&ref, entry.icon, (icon_size)(int)iconSize) != B_OK) {
            delete entry.icon;
            entry.icon = NULL;
        }
        publications->push_back(entry);
    }
}

}	// namespace shoji
