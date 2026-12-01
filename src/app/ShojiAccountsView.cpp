/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiAccountsView.h"

#include <Application.h>
#include <ControlLook.h>
#include <Cursor.h>
#include <Font.h>
#include <LayoutUtils.h>
#include <Messenger.h>
#include <Node.h>
#include <NodeInfo.h>
#include <Url.h>
#include <fs_attr.h>

#include <sen/Sen.h>
#include <sen/SenAttributes.h>
#include <sen/SenMessages.h>
#include <sen/SenOntoPeople.h>

#include <math.h>
#include <string.h>

#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiAccountsView"


namespace {

/** `SEN:REL:x-vnd.sen-labs.relation.person.account`: the attribute of the person that has the relations of the type */
BString
AccountsAttribute()
{
    BString type(sen::onto::people::mime::kHoldsAccount);
    type.RemoveFirst("relation/");
    BString attribute(sen::attr::kRelationPrefix);
    attribute << type;
    return attribute;
}


BString
ReadString(BNode& node, const char* attribute)
{
    BString value;
    node.ReadAttrString(attribute, &value);
    return value;
}

}	// namespace


ShojiAccountsView::ShojiAccountsView(const char* name)
    : BView(name, B_WILL_DRAW | B_FRAME_EVENTS)
{
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
}


ShojiAccountsView::ShojiAccountsView(BMessage* archive)
    : BView(archive)
{
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
}


BArchivable*
ShojiAccountsView::Instantiate(BMessage* archive)
{
    if (!validate_instantiation(archive, "ShojiAccountsView"))
        return NULL;
    return new ShojiAccountsView(archive);
}


ShojiAccountsView::~ShojiAccountsView()
{
    _Clear();
}


bool
ShojiAccountsView::IsAccountsAttribute(const char* attribute)
{
    return AccountsAttribute() == attribute;
}


void
ShojiAccountsView::_Clear()
{
    for (Item& item : fItems)
        delete item.icon;
    fItems.clear();
}


float
ShojiAccountsView::_IconSize() const
{
    return ceilf(be_plain_font->Size() * 1.5f);
}


void
ShojiAccountsView::SetPerson(const entry_ref& person)
{
    _Clear();

    BNode node(&person);
    const BString attribute = AccountsAttribute();
    attr_info info;
    if (node.InitCheck() == B_OK && node.GetAttrInfo(attribute.String(), &info) == B_OK && info.size > 0) {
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
            Item item;
            item.name = ReadString(accountNode, sen::onto::people::attr::kAccountName);
            if (item.name.IsEmpty())
                item.name = ref.name;
            item.service = ReadString(accountNode, sen::onto::people::attr::kAccountService);
            item.profile = ReadString(accountNode, sen::onto::people::attr::kAccountProfile);
            item.file = ref;
            const float size = _IconSize();
            item.icon = new BBitmap(BRect(0, 0, size - 1, size - 1), B_RGBA32);
            // (the icon of the file: its own if it has one, else the one of the type)
            if (BNodeInfo::GetTrackerIcon(&ref, item.icon, (icon_size)(int)size) != B_OK) {
                delete item.icon;
                item.icon = NULL;
            }
            fItems.push_back(item);
        }
    }
    _Layout();
    InvalidateLayout();
    Invalidate();
}


void
ShojiAccountsView::_Layout()
{
    // one account in a line, one below the other: a person can have many, and a line that is too long is cut off
    const float size = _IconSize();
    float y = 0;
    for (Item& item : fItems) {
        const float width = size + 4 + be_plain_font->StringWidth(item.name.String());
        item.frame = BRect(0, y, width - 1, y + size + 1);
        y += size + 4;
    }
}


int32
ShojiAccountsView::_ItemAt(BPoint where) const
{
    for (size_t i = 0; i < fItems.size(); i++) {
        if (fItems[i].frame.Contains(where))
            return (int32)i;
    }
    return -1;
}


void
ShojiAccountsView::Draw(BRect updateRect)
{
    font_height fontHeight;
    be_plain_font->GetHeight(&fontHeight);
    const float size = _IconSize();
    if (fItems.empty()) {
        SetHighUIColor(B_PANEL_TEXT_COLOR, B_DISABLED_MARK_TINT);
        DrawString("-", BPoint(0, (size + fontHeight.ascent - fontHeight.descent) / 2 + 1));
        return;
    }
    SetDrawingMode(B_OP_ALPHA);
    SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
    for (const Item& item : fItems) {
        if (item.icon != NULL)
            DrawBitmap(item.icon, item.frame.LeftTop());
        // (a link: the page of the account is opened by a click)
        SetHighUIColor(B_LINK_TEXT_COLOR);
        const BPoint at(item.frame.left + size + 4, item.frame.top + (size + fontHeight.ascent - fontHeight.descent) / 2 + 1);
        DrawString(item.name.String(), at);
    }
    SetDrawingMode(B_OP_COPY);
}


void
ShojiAccountsView::MouseDown(BPoint where)
{
    const int32 index = _ItemAt(where);
    if (index < 0)
        return;
    const Item& item = fItems[index];
    BUrl url(item.profile.String(), true);
    if (!item.profile.IsEmpty() && url.IsValid() && url.OpenWithPreferredApplication() == B_OK)
        return;
    // (an account without a page: its file is shown)
    BMessage open(B_REFS_RECEIVED);
    open.AddRef("refs", &item.file);
    be_app_messenger.SendMessage(&open);
}


void
ShojiAccountsView::MouseMoved(BPoint where, uint32 transit, const BMessage* dragMessage)
{
    const int32 index = transit == B_EXITED_VIEW ? -1 : _ItemAt(where);
    if (index >= 0) {
        const BCursor hand(B_CURSOR_ID_FOLLOW_LINK);
        SetViewCursor(&hand);
        BString tip(fItems[index].service);
        if (tip.IsEmpty())
            tip = B_TRANSLATE("Account");
        SetToolTip(tip.String());
    } else {
        const BCursor arrow(B_CURSOR_ID_SYSTEM_DEFAULT);
        SetViewCursor(&arrow);
    }
}


BSize
ShojiAccountsView::MinSize()
{
    return BSize(_IconSize(), PreferredSize().height);
}


BSize
ShojiAccountsView::PreferredSize()
{
    float width = 0, height = _IconSize() + 2;
    for (const Item& item : fItems) {
        width = max_c(width, item.frame.right + 1);
        height = item.frame.bottom + 1;
    }
    return BSize(max_c(width, be_plain_font->StringWidth("-")), height);
}


BSize
ShojiAccountsView::MaxSize()
{
    return BLayoutUtils::ComposeSize(ExplicitMaxSize(), BSize(B_SIZE_UNLIMITED, PreferredSize().height));
}


void
ShojiAccountsView::GetPreferredSize(float* width, float* height)
{
    const BSize size = PreferredSize();
    *width = size.width;
    *height = size.height;
}


void
ShojiAccountsView::FrameResized(float width, float height)
{
    Invalidate();
}
