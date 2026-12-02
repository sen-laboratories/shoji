/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiAddAccountWindow.h"

#include <Button.h>
#include <ControlLook.h>
#include <LayoutBuilder.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <PopUpMenu.h>
#include <StringView.h>
#include <TextControl.h>

#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiAddAccountWindow"

static const uint32 kMsgOk = 'SHok';
static const uint32 kMsgCancel = 'SHcn';
static const uint32 kMsgTyped = 'SHty';


ShojiAddAccountWindow::ShojiAddAccountWindow(BWindow* parent, const BMessenger& target)
    :
    BWindow(BRect(0, 0, 420, 140), B_TRANSLATE("Add account"), B_TITLED_WINDOW_LOOK, B_MODAL_SUBSET_WINDOW_FEEL,
        B_NOT_ZOOMABLE | B_NOT_RESIZABLE | B_ASYNCHRONOUS_CONTROLS | B_AUTO_UPDATE_SIZE_LIMITS | B_CLOSE_ON_ESCAPE),
    fTarget(target)
{
    fAccount = new BTextControl("account", B_TRANSLATE("Account:"), "", new BMessage(kMsgOk));
    fAccount->SetModificationMessage(new BMessage(kMsgTyped));
    fAccount->SetExplicitMinSize(BSize(be_plain_font->StringWidth("@alice@mastodon.social ") * 2.2f, B_SIZE_UNSET));

    BStringView* hint = new BStringView("hint", B_TRANSLATE("A handle (@alice@mastodon.social, alice.bsky.social), a Matrix ID (@alice:matrix.org) or the address of a profile."));
    hint->SetHighUIColor(B_PANEL_TEXT_COLOR, B_DARKEN_1_TINT);
    BFont small(be_plain_font);
    small.SetSize(small.Size() * 0.9f);
    hint->SetFont(&small);

    // (a plain name has no service in it: it is GitHub or X, as it is said here)
    BPopUpMenu* menu = new BPopUpMenu("");
    BMessage* automatic = new BMessage('SHsv');
    automatic->AddString("service", "");
    BMenuItem* first = new BMenuItem(B_TRANSLATE("Tell by the form"), automatic);
    first->SetMarked(true);
    menu->AddItem(first);
    const struct { const char* label; const char* service; } kServices[] = {
        { "GitHub", "github" }, { "X", "x" }, { "Bluesky", "bluesky" },
    };
    for (const auto& service : kServices) {
        BMessage* message = new BMessage('SHsv');
        message->AddString("service", service.service);
        menu->AddItem(new BMenuItem(service.label, message));
    }
    fService = new BMenuField("service", B_TRANSLATE("Service of a plain name:"), menu);

    BButton* cancel = new BButton("cancel", B_TRANSLATE("Cancel"), new BMessage(kMsgCancel));
    BButton* ok = new BButton("ok", B_TRANSLATE("Add"), new BMessage(kMsgOk));
    ok->MakeDefault(true);
    ok->SetEnabled(false);

    const float spacing = be_control_look->DefaultItemSpacing();
    BLayoutBuilder::Group<>(this, B_VERTICAL, spacing)
        .SetInsets(spacing * 1.5f)
        .Add(fAccount)
        .Add(hint)
        .Add(fService)
        .AddGlue()
        .AddGroup(B_HORIZONTAL, spacing)
            .AddGlue()
            .Add(cancel)
            .Add(ok)
        .End();

    if (parent != NULL)
        AddToSubset(parent);
    CenterIn(parent != NULL ? parent->Frame() : BRect(0, 0, 800, 600));
    fAccount->MakeFocus(true);
}


void
ShojiAddAccountWindow::MessageReceived(BMessage* message)
{
    switch (message->what) {
        case kMsgTyped:
        {
            BString text(fAccount->Text());
            text.Trim();
            if (BButton* ok = dynamic_cast<BButton*>(FindView("ok")))
                ok->SetEnabled(!text.IsEmpty());
            break;
        }
        case 'SHsv':
            // (the item is marked by the menu)
            break;
        case kMsgOk:
        {
            BString text(fAccount->Text());
            text.Trim();
            if (text.IsEmpty())
                break;
            BMessage entered(kMsgAccountEntered);
            entered.AddString("account", text.String());
            const char* service = "";
            if (BMenuItem* marked = fService->Menu()->FindMarked()) {
                if (BMessage* itemMessage = marked->Message())
                    service = itemMessage->GetString("service", "");
            }
            entered.AddString("service", service);
            fTarget.SendMessage(&entered);
            PostMessage(B_QUIT_REQUESTED);
            break;
        }
        case kMsgCancel:
            PostMessage(B_QUIT_REQUESTED);
            break;
        default:
            BWindow::MessageReceived(message);
    }
}
