/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2024-2026 SEN Labs e.U.
 */
#pragma once

#include <Bitmap.h>
#include <Mime.h>
#include <Messenger.h>
#include <String.h>
#include <Window.h>

#include <map>
#include <vector>
#include <set>
#include <string>

class BButton;
class BMenuBar;

#include <sen/SenFilterMenu.h>

#include "ShojiAttributes.h"
#include "ShojiNames.h"
#include "ShojiView.h"

class BGroupView;
class ShojiFormScroller;
class ShojiFoldHeader;
class ShojiNoteText;
class ShojiPropertyList;

namespace sen {
class StripeView;
}

namespace shoji { class ContextBinding; }

class ShojiWindow : public BWindow
{
    public:
                            ShojiWindow(const entry_ref *ref);
        virtual			    ~ShojiWindow();

        virtual void        MessageReceived(BMessage* message);
        virtual void        DispatchMessage(BMessage* message, BHandler* handler);
        virtual bool        QuitRequested();
        virtual void        WindowActivated(bool active);
        virtual void        FrameResized(float width, float height);

    protected:
        ShojiView*          GetViewTemplateForType(const char* mimeType);
        void                ShowUserError(const char* title, const char* message, status_t errorCode);
        status_t            GetMimeTypeForRef(const entry_ref* ref, char* mimeType);

        /** the height of the picture beside the form, as the template wants it */
        float               PictureSize() const;
        BBitmap*            LoadPicture(float height, BBitmap** full = NULL);
        void                RefreshPicture();
        /** the number of pages of a scientific paper or a Reference that has it (the attribute schema:numberOfPages), else 0 */
        int32               PageCount();
        /** "12 pages", empty without a PageCount(): the caption under the picture */
        BString             PageCountText();
        BString             StripeCaption();
        bool                IsFileWritable() const;
        status_t            LoadAttributes(const BMessage* mimeAttrInfo, const BMessage* superTypeAttrInfo);
        void                ConnectControls();
        /** the text fields of attributes that cannot be changed: not editable, greyed, their labels as they are. Only when the controls are attached: a text control makes itself editable then. */
        void                ApplyReadOnly();
        BView*              FindControl(const char* name);
        const ShojiAttribute* FindAttribute(const char* name) const;
        bool                HasChanged(const char* name);
        /** Enter completes the edit of a day or a time, Escape puts back what the field had (what is stored): true if the key was used */
        bool                HandleEditKey(BMessage* message);

        // write back to the attributes of the file
        status_t            Commit(const char* name);
        status_t            CommitAll();
        void                Revert();
        bool                HasChangesSinceOpen();
        void                UpdateRevertButton();
        // the form is centred on the line through the middle of the picture (a third of the height), as the stripe has it
        void                AlignForm();
        /** the window as high as its form needs, and the form placed in it */
        void                FitForm();
        BMenuBar*           BuildMenuBar();
        float               MenuBarHeight() const;
        float               BlockHeight() const;

        /** the editor of the text of a note, below the form (the template asks for it) */
        void                AddNoteText(BGroupView* panel);
        status_t            SaveNoteText();
        void                AskAboutNoteText();
        // the front matter of a note: a list above its text; the keys that say what an attribute says (title, date, kind, tags) follow it and set it
        void                RefreshProperties();
        /** shows of the front matter of a note what the settings of the journal and the arrow ask for */
        void                ShowFrontMatter(bool readSettings = true);
        void                PropertyChanged(const BMessage& change);
        void                SyncFrontMatter(const char* attribute, const BString& value);
        // a note with a plugin of its own (the journal): the template of another kind, what follows a changed date or kind, and the settings
        void                AskToApplyTemplate();
        void                AskNoteHelper(uint32 what);
        void                NoteAnswered(const BMessage& answer);
        void                RenameNote(const char* name);
        void                ShowNoteSettings();
        /** sends the messages that the template bound to @p attribute */
        void                SendBound(const char* attribute);

        // changes of the attributes by others (the file is watched)
        void                ExternalChange(const char* name);
        void                RefreshAccounts();
        void                RefreshPublications();
        /** both directions of the citations of a paper or a Reference, each as the sources count it and as far as it is here; "" if nothing is known */
        BString             CitationsHelp();
        /** puts CitationsHelp() into the tooltip of the field of the count, in place of the description of the attribute (which the label has) */
        void                RefreshCitations();
        /** the abstract of a work again (its file may have been linked or edited) */
        void                RefreshAbstract();
        void                OpenPublication(const BMessage& data);
        void                AddAccount(const char* account, const char* service);
        void                WireAccount();
        void                WireAccount(const entry_ref& account);
        void                WarnIfHandleDoesNotFit(const char* handle, const char* service);
        void                RenameAccount(const BMessage& data, const char* handle);
        void                OpenAccount(const BMessage& data);
        void                RemoveAccount(const BMessage& data);

        // the full name follows the first and last name while they are typed, they follow it when it is entered, as far as that is sure (see ShojiNames.h)
        bool                HasNameFields();
        void                RememberNames();
        void                NameEdited(const char* name, bool entered);
        void                SetNameField(const char* name, const char* text);
        void                PrefillNames();
        // the type of the file, what it is (its long description), as the help of the Semantic Type field
        void                ShowTypeHelp();
        void                AdoptFileValue(const char* name);
        void                AskAboutExternalChange(const ShojiAttribute& attr, const char* external, const char* mine);
        void                ShowUserEditError(const ShojiAttribute& attr, status_t errorCode);
        void                UpdateTitle();

    private:
        entry_ref           fRef;
        shoji::ContextBinding* fContext = nullptr;    ///< the rows of a context that are no attributes (ShojiContext.h)
        bool                fWritable;
        ShojiView*          fEntityView;
        ShojiAttributeList  fAttrs;
        BMessage            fValues;    // text of the attributes as stored in the file, field per name
        std::set<std::string> fDirty;   // attributes changed in the view, not stored yet
        std::map<std::string, ShojiAttributeSnapshot> fOriginal;    // the editable attributes as the file had them when it was opened
        node_ref            fNodeRef;
        std::set<std::string> fAsking;  // attributes that the user is asked about
        BButton*            fRevertButton;
        BMenuBar*           fMenuBar;
        BGroupView*         fPanel;
        ShojiFormScroller*  fScroller;
        ShojiNoteText*      fNoteText;
        ShojiFoldHeader*    fFrontHeader = NULL;    ///< folds the front matter of a note away, if that is shown at all
        BView*              fFrontRow = NULL;       ///< that label and the front matter beside it
        BString             fMetaSetting;           ///< the setting that the block was last set up for
        BView*              fNoteScroll;
        bool                fAskingText;        // the user is asked about a text that others changed
        ShojiPropertyList*  fProperties;        // the front matter of the note
        BString             fNoteHelper;        // the signature of the plugin of the note, empty without
        BString             fFromDate;          // the day and the kind before the change that the helper is asked about
        BString             fFromKind;
        BString             fOpenedName;        // the name of the file when it was opened (Revert puts it back)
        BMessenger          fNoteSettings;      // the window of the settings of the helper, if it is open
        float               fPictureHeight;
        sen::StripeView*    fStripe;            // the picture on the left, which is replaced when the thumbnail of the file is written (the place enricher does that a moment after the window was opened)
        BString             fMimeType;          // the type of the file shown
        std::vector<sen::FilterPopUpMenu*> fFilterMenus;    // the lists of common values that follow the text fields of attributes with values (ConnectControls)
        std::vector<BView*> fStoredFormFields;  // the fields among them whose values stand for what is stored (shoji::SetStoredForms)
        BString             fPendingPlace;  // the text of a Location that the place enricher is looking up: its place is opened when it is linked
        shoji::NameLink     fNameLink;      // the name fields before the last change
        bool                fNameSync;      // the window sets a name field itself: no change of the user
        std::set<std::string> fAutoNamed;   // name fields that followed another one and are stored with it
};
