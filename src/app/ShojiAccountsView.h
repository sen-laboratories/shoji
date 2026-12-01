/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Bitmap.h>
#include <Entry.h>
#include <String.h>
#include <View.h>

#include <vector>

/**
 * The accounts that a person holds (the Account relation, foaf:holdsAccount): the name of each account with the icon of its file, one below the other. A click opens the page of the account
 * (foaf:accountProfilePage) in the browser, or the Account file in Shoji if it has none; the tooltip names the service. Read-only: accounts are made and related by Robin or in the file manager.
 */
class ShojiAccountsView : public BView {
    public:
                        ShojiAccountsView(const char* name);
                        ShojiAccountsView(BMessage* archive);
        virtual        ~ShojiAccountsView();

        /** the view is part of the template of a person, which is archived and restored */
        static BArchivable* Instantiate(BMessage* archive);

        /** shows the accounts of this person (again) */
        void            SetPerson(const entry_ref& person);
        /** whether a change of this attribute of the person changes the accounts */
        static bool     IsAccountsAttribute(const char* attribute);

        virtual void    Draw(BRect updateRect);
        virtual void    MouseDown(BPoint where);
        virtual void    MouseMoved(BPoint where, uint32 transit, const BMessage* dragMessage);
        virtual BSize   MinSize();
        virtual BSize   PreferredSize();
        virtual BSize   MaxSize();
        virtual void    GetPreferredSize(float* width, float* height);
        virtual void    FrameResized(float width, float height);

    private:
        struct Item {
            BString     name;
            BString     service;
            BString     profile;
            entry_ref   file;
            BBitmap*    icon;
            BRect       frame;
        };

        void            _Clear();
        void            _Layout();
        int32           _ItemAt(BPoint where) const;
        float           _IconSize() const;

        std::vector<Item>   fItems;
};
