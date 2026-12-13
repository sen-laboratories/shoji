/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Message.h>
#include <Messenger.h>
#include <String.h>
#include <Window.h>

class BButton;
class BMessageRunner;
class BStringView;
class ShojiMessageView;

/**
 * The settings of a plugin of SEN, opened from the form of a file that the plugin looks after (a journal entry): the same form as in the settings window of SEN, over the same
 * protocol (sensei::cmd::kSettings, kSettingsSet, kSettingsClose). The plugin keeps and validates its settings; this window never reads or writes a settings file.
 */
class ShojiPluginSettingsWindow : public BWindow {
public:
                        ShojiPluginSettingsWindow(const char* signature, const char* title, BRect over);
    virtual            ~ShojiPluginSettingsWindow();

    virtual void        MessageReceived(BMessage* message);
    virtual bool        QuitRequested();

    static const uint32 kShow = 'SHpw';

private:
    void                _Ask();
    void                _Ready(BMessage* message);
    void                _Send(const BMessage& changes);
    void                _Answered(BMessage* message);
    void                _Show(const BMessage& settings);
    void                _Wait(bool waiting);

    BString             fSignature;
    BString             fTitle;
    ShojiMessageView*   fForm;
    BStringView*        fStatus;
    BButton*            fRevert;
    BButton*            fDefaults;
    BMessenger          fSession;       // the instance of the plugin that has our session
    BMessage            fSettings;
    BMessage            fSchema;
    BMessage            fDefaultSettings;
    BMessage            fResend;        // changes that wait for the plugin to be started again
    BMessageRunner*     fTimeout;
};
