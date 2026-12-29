/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */

#include "ShojiPluginSettings.h"

#include <Button.h>
#include <Catalog.h>
#include <ControlLook.h>
#include <LayoutBuilder.h>
#include <MessageRunner.h>
#include <Roster.h>
#include <StringView.h>

#include <algorithm>
#include <string.h>

#include <sen/SenMessagePath.h>
#include <sen/SenMessages.h>
#include <sen/SenSettingsForm.h>
#include <sen/Sensei.h>

#include "../message/ShojiMessageView.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiPluginSettings"

namespace form = sen::settings::form;

static const uint32 kMsgRevertSettings = 'SPrv';
static const uint32 kMsgDefaultSettings = 'SPdf';
static const uint32 kMsgNoAnswer = 'SPna';
static const bigtime_t kAnswerTime = 15000000;


ShojiPluginSettingsWindow::ShojiPluginSettingsWindow(const char* signature, const char* title, BRect over)
    :
    BWindow(BRect(0, 0, 100, 100), title, B_TITLED_WINDOW, B_ASYNCHRONOUS_CONTROLS | B_AUTO_UPDATE_SIZE_LIMITS | B_NOT_ZOOMABLE),
    fSignature(signature),
    fTitle(title),
    fTimeout(NULL)
{
    fForm = new ShojiMessageView("settings");
    fStatus = new BStringView("status", "");
    fStatus->SetTruncation(B_TRUNCATE_END);
    fStatus->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
    // (the form says how large it is: the window grows with it; this keeps it from being narrow)
    fStatus->SetExplicitMinSize(BSize(be_plain_font->StringWidth("M") * 24, B_SIZE_UNSET));
    fRevert = new BButton("revert", B_TRANSLATE("Revert"), new BMessage(kMsgRevertSettings));
    fDefaults = new BButton("defaults", B_TRANSLATE("Defaults"), new BMessage(kMsgDefaultSettings));
    fRevert->SetEnabled(false);
    fDefaults->SetEnabled(false);

    BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
        .SetInsets(B_USE_WINDOW_SPACING)
        .Add(fForm, 1.0f)
        .AddGroup(B_HORIZONTAL)
            .Add(fStatus)
            .AddGlue()
            .Add(fDefaults)
            .Add(fRevert)
        .End();

    MoveTo(over.left + 40, over.top + 40);
    MoveOnScreen();
    _Ask();
}


ShojiPluginSettingsWindow::~ShojiPluginSettingsWindow()
{
    delete fTimeout;
}


bool ShojiPluginSettingsWindow::QuitRequested()
{
    fForm->CommitPending();
    if (fSession.IsValid())
        fSession.SendMessage(sensei::cmd::kSettingsClose);
    return true;
}


void ShojiPluginSettingsWindow::_Wait(bool waiting)
{
    delete fTimeout;
    fTimeout = NULL;
    if (waiting) {
        BMessage none(kMsgNoAnswer);
        fTimeout = new BMessageRunner(BMessenger(this), &none, kAnswerTime, 1);
    }
}


void ShojiPluginSettingsWindow::_Ask()
{
    BMessage ask(sensei::cmd::kSettings);
    ask.AddMessenger(sensei::key::kReplyTo, BMessenger(this));
    status_t status = be_roster->Launch(fSignature.String(), &ask);
    if (status != B_OK && status != B_ALREADY_RUNNING) {
        BString text(B_TRANSLATE("Couldn't start the plugin: %error%"));
        text.ReplaceAll("%error%", strerror(status));
        fStatus->SetText(text.String());
        return;
    }
    _Wait(true);
}


void ShojiPluginSettingsWindow::_Show(const BMessage& settings)
{
    fSettings = settings;
    fForm->SetData(fSettings, fSchema.IsEmpty() ? NULL : &fSchema, fDefaultSettings.IsEmpty() ? NULL : &fDefaultSettings);
    fForm->SetTarget(BMessenger(this));
    Layout(true);
    MoveOnScreen();
}


void ShojiPluginSettingsWindow::_Ready(BMessage* message)
{
    _Wait(false);
    if (message->ReturnAddress().IsValid())
        fSession = message->ReturnAddress();
    BMessage settings;
    if (message->GetInt32(form::kFieldResult, B_OK) != B_OK || message->FindMessage(form::kFieldSettings, &settings) != B_OK) {
        fStatus->SetText(B_TRANSLATE("This plugin has no settings."));
        return;
    }
    fSchema.MakeEmpty();
    fDefaultSettings.MakeEmpty();
    message->FindMessage(form::kFieldSchema, &fSchema);
    message->FindMessage(form::kFieldDefaults, &fDefaultSettings);
    fStatus->SetText("");
    _Show(settings);
    fDefaults->SetEnabled(!fDefaultSettings.IsEmpty());
    if (!fResend.IsEmpty()) {
        const BMessage changes(fResend);
        fResend.MakeEmpty();
        _Send(changes);
    }
}


void ShojiPluginSettingsWindow::_Send(const BMessage& changes)
{
    BMessage set(sensei::cmd::kSettingsSet);
    set.AddMessage(form::kFieldSettings, &changes);
    if (fSession.IsValid() && fSession.SendMessage(&set, this) == B_OK)
        return;
    // (a plugin ends its session when nothing was said to it for a minute: it is started again, and the change goes after its answer)
    fSession = BMessenger();
    fResend = changes;
    _Ask();
}


void ShojiPluginSettingsWindow::_Answered(BMessage* message)
{
    const status_t result = message->GetInt32(form::kFieldResult, B_OK);
    const char* detail = message->GetString(sen::key::kDetail, "");
    fStatus->SetText(result == B_OK ? "" : (detail[0] != '\0' ? detail : strerror(result)));
    BMessage settings, schema;
    const bool newSchema = message->FindMessage(form::kFieldSchema, &schema) == B_OK && !schema.HasSameData(fSchema, true, true);
    if (newSchema)
        fSchema = schema;
    if (message->FindMessage(form::kFieldSettings, &settings) == B_OK && (newSchema || !settings.HasSameData(fSettings, true, true)))
        _Show(settings);
}


void ShojiPluginSettingsWindow::MessageReceived(BMessage* message)
{
    switch (message->what) {
        case kShow:
            Activate();
            break;
        case sensei::cmd::kSettingsReply:
            _Ready(message);
            break;
        case form::kChanged:
        {
            BMessage settings;
            if (message->FindMessage(form::kFieldSettings, &settings) != B_OK)
                break;
            fSettings = settings;
            BMessage changes;
            const char* path;
            if (message->FindString(form::kFieldPath, &path) == B_OK)
                sen::settings::CopyValue(settings, path, &changes, path);
            else
                changes = settings;
            fRevert->SetEnabled(true);
            _Send(changes);
            break;
        }
        case form::kAction:
        {
            const char* path;
            if (message->FindString(form::kFieldPath, &path) != B_OK)
                break;
            BMessage changes;
            changes.AddBool(path, true);
            _Send(changes);
            break;
        }
        case form::kRefused:
            fStatus->SetText(message->GetString(form::kFieldDetail, ""));
            break;
        case kMsgRevertSettings:
            fForm->Revert();
            fRevert->SetEnabled(false);
            break;
        case kMsgDefaultSettings:
            fForm->Defaults();
            break;
        case kMsgNoAnswer:
            fStatus->SetText(B_TRANSLATE("The plugin isn't responding."));
            break;
        default:
            if (message->IsReply())
                _Answered(message);
            else
                BWindow::MessageReceived(message);
    }
}
