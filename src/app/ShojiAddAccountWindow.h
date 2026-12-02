/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Messenger.h>
#include <Window.h>

class BMenuField;
class BTextControl;

/** The message that the window sends to its target when the user adds the account: the strings `account` (what was typed) and `service` (`github`, `x`, `bluesky`, or empty: the form tells). */
const uint32 kMsgAccountEntered = 'SHae';

/**
 * Asks for an account of a person on a service on the net: a handle (`@alice@mastodon.social`, `alice.bsky.social`), a Matrix ID or the address of a profile, and the service if it is a plain
 * name (GitHub, X). Shoji gives it to Robin, which makes the Account file beside the person and relates it.
 */
class ShojiAddAccountWindow : public BWindow {
    public:
                        ShojiAddAccountWindow(BWindow* parent, const BMessenger& target);

        virtual void    MessageReceived(BMessage* message);

    private:
        BMessenger      fTarget;
        BTextControl*   fAccount;
        BMenuField*     fService;
};
