/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2024-2026 SEN Labs e.U.
 */

#include <Alert.h>
#include <Invoker.h>
#include <Menu.h>
#include <PopUpMenu.h>
#include <MenuBar.h>
#include <MenuItem.h>
#include <MessageRunner.h>
#include <NodeMonitor.h>
#include <Bitmap.h>
#include <Button.h>
#include <Roster.h>
#include <Screen.h>
#include <ScrollView.h>
#include <ScrollBar.h>
#include <ControlLook.h>
#include <CheckBox.h>
#include <Entry.h>
#include <Errors.h>
#include <DataIO.h>
#include <Directory.h>
#include <GridLayout.h>
#include <GroupLayout.h>
#include <GroupView.h>
#include <LayoutItem.h>
#include <SpaceLayoutItem.h>
#include <algorithm>
#include <set>
#include <vector>
#include <cmath>
#include <cstdio>
#include <fs_attr.h>
#include <MimeType.h>
#include <NodeInfo.h>
#include <Path.h>
#include <PathFinder.h>
#include <StringList.h>
#include <TextControl.h>
#include <TranslationUtils.h>
#include <Url.h>
#include <Volume.h>
#include <unistd.h>

#include <sen/SenAttributes.h>
#include <sen/SenList.h>
#include <sen/SenNote.h>
#include <sen/SenNoteTemplates.h>
#include <sen/SenOntoJournal.h>
#include <sen/Sensei.h>
#include <sen/SenOntoPapers.h>
#include <sen/SenOntoPeople.h>
#include <sen/SenStripeDialog.h>

#include <string.h>

#include "ShojiApp.h"
#include "ShojiAccounts.h"
#include "ShojiPublications.h"
#include "ShojiAbstract.h"
#include "../templates/FormColumns.h"
#include "ShojiFoldHeader.h"
#include "ShojiFormScroller.h"
#include "ShojiNoteText.h"
#include "ShojiPluginSettings.h"
#include "ShojiPropertyList.h"
#include "../templates/ShojiTemplateOptions.h"
#include "ShojiLinkLabel.h"
#include <sen/SenAttrValues.h>
#include <sen/SenRepeatPicker.h>
#include <sen/SenRecurrence.h>
#include <sen/SenTimeAttributes.h>
#include <sen/SenPrivacy.h>

#include "ShojiWindow.h"
#include "ShojiView.h"
#include "ShojiGenericFormView.h"
#include "ShojiTemplateView.h"
#include "../templates/entity/x-vnd.sen-labs.entity.place/PlaceMapView.h"
#include "ShojiContext.h"
#include <sen/SenMimeTypes.h>
#include "ShojiDateControl.h"
#include "ShojiDateTimeControl.h"
#include "ShojiListControl.h"
#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiWindow"


static const char* kAttrThumbnail = "Media:Thumbnail";
static const char* kAttrPageCount = "schema:numberOfPages";
static const ssize_t kMaxThumbnailSize = 4 * 1024 * 1024;
static const float kPictureHeight = 128;
static const uint32 kMsgRevert = 'SHrv';
static const uint32 kMsgSaveText = 'SHsv';
static const uint32 kMsgTextChoice = 'SHtc';
static const uint32 kMsgApplyTemplate = 'SHat';
static const uint32 kMsgNoteSettings = 'SHns';
static const uint32 kMsgFoldFront = 'SHff';
static const uint32 kMsgOpenOtherNote = 'SHoo';
// the lines of text that the editor of a note has at least, and when its window opens
static const float kMinNoteLines = 6;
static const float kNoteLines = 18;
static const uint32 kMsgExternalChoice = 'SHxc';
static const uint32 kMsgRefreshAccounts = 'SHra';
// the names of a person (they follow each other, see NameEdited)
static const char* const kFullName = "foaf:name";
static const char* const kFirstName = "foaf:givenName";
static const char* const kLastName = "foaf:familyName";
static const char* const kRobinSignature = "application/x-vnd.sen-plugin.sen-labs.person-enricher";

// the link labels of the form are told the file (a link to an organization looks for it from there)
static void SetLinkFile(BView* view, const entry_ref& file)
{
    if (view == NULL)
        return;
    if (ShojiLinkLabel* link = dynamic_cast<ShojiLinkLabel*>(view))
        link->SetFile(file);
    for (int32 i = 0; i < view->CountChildren(); i++)
        SetLinkFile(view->ChildAt(i), file);
}

ShojiWindow::ShojiWindow(const entry_ref* ref) : BWindow(
    BRect(BPoint(320.0, 128.0), BSize(580.0, 576.0)),
    B_TRANSLATE("Shoji Entity Viewer"),
    B_DOCUMENT_WINDOW,
    B_AUTO_UPDATE_SIZE_LIMITS),    // (the window is never smaller than its form needs; no B_WILL_ACCEPT_FIRST_CLICK: a click in the window would pass through without activating it)
    fRef(*ref),
    fWritable(false),
    fEntityView(NULL),
    fRevertButton(NULL),
    fMenuBar(NULL),
    fPanel(NULL),
    fScroller(NULL),
    fNoteText(NULL),
    fNoteScroll(NULL),
    fAskingText(false),
    fProperties(NULL),
    fOpenedName(ref->name),
    fPictureHeight(0),
    fStripe(NULL),
    fNameSync(false)
{
	// as the About windows of SEN: the picture on a dark stripe on the left, the entity on the light panel
	BGroupLayout* outer = new BGroupLayout(B_VERTICAL, 0);
	SetLayout(outer);
	outer->Owner()->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	fMenuBar = BuildMenuBar();
	outer->AddView(fMenuBar);
	BGroupView* content = new BGroupView(B_HORIZONTAL, 0);
	content->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	outer->AddView(content);
	BGroupLayout* root = content->GroupLayout();
    UpdateTitle();
    status_t result;

    // get MIME type for view template lookup
    char mimeTypeStr[B_MIME_TYPE_LENGTH];
    BMimeType mimeType;

    result = GetMimeTypeForRef(ref, mimeTypeStr);
    if (result == B_OK) {
        mimeType.SetTo(mimeTypeStr);
        result = mimeType.InitCheck();
    }
    if (result != B_OK) {
                ShowUserError("MIME type error", "Couldn't determine the file's MIME type.", result);
        PostMessage(B_QUIT_REQUESTED);
        return;
    }
    // store MIME type attribute info to check for displayable or editable flags
    BMessage mimeAttrInfo;
    result = mimeType.GetAttrInfo(&mimeAttrInfo);
    if (result != B_OK) {
                ShowUserError("Attribute info error", "Couldn't load attribute definitions for this file type.", result);
        PostMessage(B_QUIT_REQUESTED);
        return;
    }
    BMimeType superType;
    BMessage superTypeAttrInfo;
    if (mimeType.GetSupertype(&superType) == B_OK)
        superType.GetAttrInfo(&superTypeAttrInfo);

    fMimeType = mimeType.Type();

    // attributes are edited only if the file can be written
    fWritable = IsFileWritable();

    result = LoadAttributes(&mimeAttrInfo, &superTypeAttrInfo);
    if (result != B_OK) {
                ShowUserError("Couldn't open view", "Couldn't prepare this file's data for display.", result);
        PostMessage(B_QUIT_REQUESTED);
        return;
    }

    // look up suitable template by mimeType
    fEntityView = GetViewTemplateForType(mimeType.Type());
    if (fEntityView == NULL) {
        PostMessage(B_QUIT_REQUESTED);
        return;
    }

    // (the map of a restricted or private place is not fetched by itself: the map server would learn where it is)
    if (PlaceMapView* map = dynamic_cast<PlaceMapView*>(fEntityView->GetView()->FindView(PlaceMapView::ViewName())))
        map->SetHeld(sen::privacy::LookupLevel(fRef) != sen::access::kPublic);
    fEntityView->Populate(fAttrs, &fValues);
    if (fMimeType == sen::mime::kContext) {
        fContext = new shoji::ContextBinding(fRef, fEntityView->GetView());
        AddHandler(fContext);
        fContext->Build();
    }
    SetLinkFile(fEntityView->GetView(), fRef);
    RefreshAccounts();
    RefreshPublications();
    ShowTypeHelp();

    BGroupView* panel = new BGroupView(B_VERTICAL, 0);
    panel->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    panel->GroupLayout()->SetInsets(0, sen::DialogMargin(), sen::DialogMargin(), sen::DialogMargin());
    panel->GroupLayout()->SetSpacing(be_control_look->DefaultItemSpacing());
    // the entity takes the width that the window gets, but not more height than its controls ask for: it is centred, see AlignForm()
    BView* entity = fEntityView->GetView();
    entity->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, entity->PreferredSize().Height()));
    panel->AddChild(entity);
    if (fEntityView->EditsText()) {
        fNoteHelper = fEntityView->Options().GetString(SHOJI_FIELD_NOTE_HELPER, "");
        AddNoteText(panel);
    }

    // the changes are stored as they are made: this takes them back, to the file as it was opened
    fRevertButton = new BButton("revert", B_TRANSLATE("Revert"), new BMessage(kMsgRevert));
    fRevertButton->SetEnabled(false);
    BGroupView* buttons = new BGroupView(B_HORIZONTAL, 0);
    if (!fNoteHelper.IsEmpty())
        buttons->GroupLayout()->AddView(new BButton("settings", B_TRANSLATE("Settings" B_UTF8_ELLIPSIS), new BMessage(kMsgNoteSettings)));
    buttons->GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());
    buttons->GroupLayout()->AddView(fRevertButton);
    panel->AddChild(buttons);
    // (the form and its button are one block, centred by AlignForm(); what is left over is below it)
    if (fNoteText == NULL)
        panel->GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());

    BBitmap* full = NULL;
    BBitmap* picture = LoadPicture(PictureSize(), &full);
    fPictureHeight = picture != NULL ? picture->Bounds().Height() + 1 : 0;
    fStripe = new sen::StripeView(picture, full);
    fStripe->SetCaption(StripeCaption().String());
    // (the name of a context is a link to its folder)
    if (fContext != NULL)
        fStripe->SetCaptionLink(BMessage(shoji::kMsgContextFolder), BMessenger(fContext));
    root->AddView(fStripe);
    // (the form scrolls if the window is lower than it needs: it can be made as low as one likes)
    fScroller = new ShojiFormScroller(panel);
    root->AddView(fScroller);
    root->AddView(fScroller->BarColumn());
    fPanel = panel;
    // (the columns measured again in the window: the fields have their final width only there)
    FormColumns::Balance(entity);
    ConnectControls();
    if (fContext != NULL)
        fContext->Attach();
    ApplyReadOnly();
    // a full name of two words with no first and last name: they are filled in (a change like one that is typed, stored with the others or taken back with Revert)
    RememberNames();
    PrefillNames();

    FitForm();
    RefreshCitations();

    // others may change the attributes while the window is open
    BNode node(&fRef);
    if (node.GetNodeRef(&fNodeRef) == B_OK)
        watch_node(&fNodeRef, fNoteText != NULL ? B_WATCH_ATTR | B_WATCH_STAT : B_WATCH_ATTR, this);
    if (fNoteText != NULL)
        fNoteText->MakeFocus(true);
}

ShojiWindow::~ShojiWindow()
{
    stop_watching(this);

    if (fContext != NULL) {
        RemoveHandler(fContext);
        delete fContext;
    }

    // (the lists follow text views of this window: they end while the views are there)
    for (sen::FilterPopUpMenu* menu : fFilterMenus)
        delete menu;
    fFilterMenus.clear();
    for (BView* field : fStoredFormFields)
        shoji::ForgetStoredForms(field);
    fStoredFormFields.clear();

    if (fEntityView != NULL) {
        // the window deletes its views; one that never was added (a failed setup) is ours
        BView* view = fEntityView->GetView();
        if (view != NULL && view->Window() == NULL && view->Parent() == NULL)
            delete view;
        delete fEntityView;
    }
}

float ShojiWindow::PictureSize() const
{
    return floorf(kPictureHeight * (fEntityView != NULL ? fEntityView->PictureScale() : 1));
}

// The stamp of a retracted work, a picture with transparency of the package of the Papers ontology.
static const char* kRetractedStamp = "sen/ontologies/papers/images/retracted-stamp.png";

static bool IsRetracted(BNode& node)
{
    BString status;
    return node.ReadAttrString(sen::onto::papers::attr::kStatus, &status) == B_OK && status == "retracted";
}

// A retracted work shows it: the stamp lies across its picture, as transparent as it is drawn. The picture that comes in is replaced (and stays as it is if there is no
// stamp). Blended here: app_server is not asked to scale a bitmap with transparency (it can crash, see sento/docs/haiku-issues.md).
static BBitmap* StampRetracted(BBitmap* picture)
{
    if (picture == NULL || !picture->IsValid() || (picture->ColorSpace() != B_RGB32 && picture->ColorSpace() != B_RGBA32))
        return picture;
    BStringList paths;
    if (BPathFinder::FindPaths(B_FIND_PATH_DATA_DIRECTORY, kRetractedStamp, B_FIND_PATH_EXISTING_ONLY, paths) != B_OK || paths.IsEmpty())
        return picture;
    BBitmap* drawing = BTranslationUtils::GetBitmapFile(paths.StringAt(0).String());
    if (drawing == NULL || drawing->ColorSpace() != B_RGBA32) {
        delete drawing;
        return picture;
    }

    // as wide as the picture, as far as its height allows it
    const int32 width = picture->Bounds().IntegerWidth() + 1, height = picture->Bounds().IntegerHeight() + 1;
    const float ratio = (drawing->Bounds().Height() + 1) / (drawing->Bounds().Width() + 1);
    BBitmap* stamp = sen::ScaleDown(drawing, std::max(1.0f, floorf(std::min(width * ratio, (float)height))));
    delete drawing;
    BBitmap* stamped = new BBitmap(BRect(0, 0, width - 1, height - 1), B_RGBA32);
    if (stamp == NULL || !stamp->IsValid() || !stamped->IsValid()) {
        delete stamp;
        delete stamped;
        return picture;
    }

    const bool hasAlpha = picture->ColorSpace() == B_RGBA32;
    const int32 stampWidth = stamp->Bounds().IntegerWidth() + 1, stampHeight = stamp->Bounds().IntegerHeight() + 1;
    const int32 left = (width - stampWidth) / 2, top = (height - stampHeight) / 2;
    for (int32 y = 0; y < height; y++) {
        const uint8* from = (const uint8*)picture->Bits() + y * picture->BytesPerRow();
        uint8* to = (uint8*)stamped->Bits() + y * stamped->BytesPerRow();
        for (int32 x = 0; x < width; x++, from += 4, to += 4) {
            const uint32 below = hasAlpha ? from[3] : 255;
            uint32 above = 0;
            const uint8* ink = NULL;
            if (x >= left && x < left + stampWidth && y >= top && y < top + stampHeight) {
                ink = (const uint8*)stamp->Bits() + (y - top) * stamp->BytesPerRow() + (x - left) * 4;
                above = ink[3];
            }
            // (one over the other: what each counts is how opaque it is, so that the stamp also shows where the picture has nothing, as beside an icon)
            const uint32 rest = below * (255 - above) / 255;
            const uint32 alpha = above + rest;
            for (int channel = 0; channel < 3; channel++)
                to[channel] = alpha == 0 ? 0 : ((above > 0 ? ink[channel] * above : 0) + from[channel] * rest) / alpha;
            to[3] = alpha;
        }
    }
    delete stamp;
    delete picture;
    return stamped;
}

// The thumbnail of the file (the standard attribute Media:Thumbnail, an encoded image, as Tracker and BERT have it),
// scaled down to the height; else the icon of the file, which is a vector icon and so as sharp as it is large.
BBitmap* ShojiWindow::LoadPicture(float height, BBitmap** full)
{
    if (full != NULL)
        *full = NULL;
    BNode node(&fRef);
    const bool retracted = IsRetracted(node);
    attr_info info;
    if (node.GetAttrInfo(kAttrThumbnail, &info) == B_OK && info.size > 0 && info.size <= kMaxThumbnailSize) {
        BMallocIO data;
        data.SetSize(info.size);
        if (node.ReadAttr(kAttrThumbnail, info.type, 0, (void*)data.Buffer(), info.size) == info.size) {
            BBitmap* thumbnail = BTranslationUtils::GetBitmap(&data);
            BBitmap* scaled = sen::ScaleDown(thumbnail, height);
            // the thumbnail itself is the picture that a click shows, if it is larger than it is shown
            if (full != NULL && thumbnail != NULL && scaled != NULL && thumbnail->Bounds().Height() > scaled->Bounds().Height() + 1)
                *full = thumbnail;
            else
                delete thumbnail;
            // a document of several pages is a stack of sheets (drawn here: the thumbnail is its first page)
            if (scaled != NULL) {
                // (on the first page only: before the other sheets are put under it)
                if (retracted) {
                    scaled = StampRetracted(scaled);
                    if (full != NULL)
                        *full = StampRetracted(*full);
                }
                const int32 sheets = sen::SheetsUnder(PageCount());
                if (full != NULL)
                    *full = sen::StackSheets(*full, sheets);
                return sen::StackSheets(scaled, sheets);
            }
        }
    }

    BBitmap* icon = new BBitmap(BRect(0, 0, height - 1, height - 1), B_RGBA32);
    if (icon->IsValid() && BNodeInfo::GetTrackerIcon(&fRef, icon, (icon_size)(int)height) == B_OK)
        return retracted ? StampRetracted(icon) : icon;

    delete icon;
    return NULL;
}

// The picture of the stripe again: a thumbnail has been written (or changed, or taken away: the icon of the file is the picture then).
void ShojiWindow::RefreshPicture()
{
    if (fStripe == NULL)
        return;
    BBitmap* full = NULL;
    BBitmap* picture = LoadPicture(PictureSize(), &full);
    fPictureHeight = picture != NULL ? picture->Bounds().Height() + 1 : 0;
    fStripe->SetPicture(picture, full);
    fStripe->SetCaption(StripeCaption().String());
    AlignForm();
}

// The number of pages of a paper (or of the work, as its publication has them).
int32 ShojiWindow::PageCount()
{
    if (fMimeType != sen::onto::papers::mime::kScientificPaper && fMimeType != sen::onto::papers::mime::kReference)
        return 0;
    BNode node(&fRef);
    int32 pages = 0;
    if (node.InitCheck() != B_OK || node.ReadAttr(kAttrPageCount, B_INT32_TYPE, 0, &pages, sizeof(pages)) != (ssize_t)sizeof(pages))
        return 0;
    return std::max(pages, (int32)0);
}

// The number of pages under the picture: "12 pages".
// What stands below the picture: the name of a context (a link), else how many pages a document has.
BString ShojiWindow::StripeCaption()
{
    return fContext != NULL ? BString(fRef.name) : PageCountText();
}

BString ShojiWindow::PageCountText()
{
    const int32 pages = PageCount();
    if (pages == 0)
        return BString();
    if (pages == 1)
        return BString(B_TRANSLATE("1 page"));
    BString number;
    number << pages;
    BString text(B_TRANSLATE("%count% pages"));
    text.ReplaceFirst("%count%", number);
    return text;
}

void ShojiWindow::DispatchMessage(BMessage* message, BHandler* handler)
{
    if (message->what == B_KEY_DOWN && HandleEditKey(message))
        return;
    BWindow::DispatchMessage(message, handler);
}

bool ShojiWindow::HandleEditKey(BMessage* message)
{
    const char* bytes = NULL;
    if (message->FindString("bytes", &bytes) != B_OK || bytes == NULL || bytes[0] == '\0' || bytes[1] != '\0')
        return false;
    const char key = bytes[0];
    if ((key != B_ESCAPE && key != B_ENTER) || (modifiers() & (B_COMMAND_KEY | B_CONTROL_KEY | B_OPTION_KEY)) != 0)
        return false;

    // the field that the focus is in (the focus is in a part of a control)
    for (BView* view = CurrentFocus(); view != NULL; view = view->Parent()) {
        for (const ShojiAttribute& attr : fAttrs) {
            if (!attr.editable || FindControl(attr.name.String()) != view)
                continue;
            const char* name = attr.name.String();
            if (key == B_ENTER) {
                // (a text field takes Enter itself)
                ShojiDateTimeControl* dateTime = dynamic_cast<ShojiDateTimeControl*>(view);
                if (dateTime == NULL || !dateTime->IsEdited())
                    return false;
                dateTime->CommitEdit();
                return true;
            }
            // Escape: the field shows what is stored again
            if (!HasChanged(name))
                return false;
            BString stored;
            fValues.FindString(name, &stored);
            shoji::SetControlValue(view, stored.String());
            fDirty.erase(name);
            UpdateTitle();
            UpdateRevertButton();
            return true;
        }
    }
    return false;
}

void ShojiWindow::MessageReceived(BMessage* message)
{
    switch (message->what) {
        case shoji::kMsgContextRenamed:
            if (message->FindRef("refs", &fRef) == B_OK) {
                fOpenedName = fRef.name;
                SetLinkFile(fEntityView->GetView(), fRef);
                UpdateTitle();
                if (fStripe != NULL)
                    fStripe->SetCaption(StripeCaption().String());
            }
            break;
        case shoji::kMsgContextResized:
        {
            // (rows were added or taken away: the form is as high as it asks for now)
            BView* entity = fEntityView->GetView();
            entity->InvalidateLayout(true);
            // (measured again without the limit of before; the minimum can be more than the preferred height once the date controls are in the window)
            entity->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
            entity->InvalidateLayout(true);
            entity->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, std::max(entity->PreferredSize().Height(), entity->MinSize().Height())));
            FitForm();
            break;
        }
        case SHOJI_MSG_ATTR_EDITED:
        case SHOJI_MSG_ATTR_COMMIT:
        {
            const char* name = NULL;
            if (message->FindString(SHOJI_FIELD_ATTR, &name) != B_OK)
                break;

            if (message->what == SHOJI_MSG_ATTR_COMMIT) {
                // (the first and the last name follow the full name when it is entered, not while it is typed: "Gregor BRosenauer" on the way to
                //  "Gregor B. Rosenauer" is two words too)
                if (strcmp(name, kFullName) == 0)
                    NameEdited(name, true);
                Commit(name);
                // the name fields that followed the one that was typed are stored with it
                fAutoNamed.erase(name);
                std::set<std::string> followed;
                followed.swap(fAutoNamed);
                for (const std::string& other : followed)
                    Commit(other.c_str());
                RememberNames();
            } else {
                NameEdited(name, false);
                // typing back to the stored value is no change
                if (HasChanged(name))
                    fDirty.insert(name);
                else
                    fDirty.erase(name);
                UpdateTitle();
                UpdateRevertButton();
            }
            break;
        }
        case SHOJI_MSG_CHOSEN:
        {
            // a value was picked from the list of common values (it is in the field already): it is stored, as if it had been typed and entered
            const char* name = NULL;
            if (message->FindString(SHOJI_FIELD_ATTR, &name) == B_OK)
                Commit(name);
            break;
        }
        case SHOJI_MSG_REPEAT_PICKER:
        {
            BView* field = FindControl(sen::recurrence::kWords);
            BPoint where(100, 100);
            if (field != NULL)
                where = field->ConvertToScreen(BPoint(field->Bounds().left, field->Bounds().bottom + 2));
            BMessage done(SHOJI_MSG_REPEAT_DONE);
            sen::RepeatPickerLabels labels;
            labels.title = B_TRANSLATE("Repeat");
            labels.every = B_TRANSLATE("Every");
            labels.units[0] = B_TRANSLATE("days");
            labels.units[1] = B_TRANSLATE("weeks");
            labels.units[2] = B_TRANSLATE("months");
            labels.units[3] = B_TRANSLATE("years");
            labels.ends = B_TRANSLATE("Ends");
            labels.never = B_TRANSLATE("Never");
            labels.after = B_TRANSLATE("After");
            labels.times = B_TRANSLATE("times");
            labels.on = B_TRANSLATE_COMMENT("On", "the last day of a repeat");
            labels.doesNotRepeat = B_TRANSLATE("Doesn't repeat");
            labels.ok = B_TRANSLATE("OK");
            labels.cancel = B_TRANSLATE("Cancel");
            labels.more = B_TRANSLATE("This recurrence uses options that can't be edited here. Clicking OK will replace it.");
            new sen::RepeatPickerWindow(where, fRef, BMessenger(this), &done, labels);
            break;
        }
        case SHOJI_MSG_REPEAT_DONE:
            // (the picker wrote the words and the rule into the file: the field shows them)
            ExternalChange(sen::recurrence::kWords);
            break;
        case kMsgRevert:
            Revert();
            break;
        case ShojiNoteText::kMsgEdited:
            UpdateTitle();
            UpdateRevertButton();
            break;
        case ShojiNoteText::kMsgSave:
            SaveNoteText();
            break;
        case kMsgSaveText:
            CommitAll();
            break;
        case ShojiPropertyList::kChanged:
            PropertyChanged(*message);
            break;
        case kMsgApplyTemplate:
        {
            const int32 which = message->GetInt32("which", 0);
            AskNoteHelper(which == 1 ? sensei::cmd::kNoteTemplate : sensei::cmd::kNoteMoved);
            break;
        }
        case sensei::cmd::kNoteAnswer:
            NoteAnswered(*message);
            break;
        case kMsgFoldFront:
            // (the arrow only opens and folds: the setting is read when the window is opened or activated, so the block does not vanish under the mouse)
            ShowFrontMatter(false);
            break;
        case kMsgNoteSettings:
            ShowNoteSettings();
            break;
        case kMsgOpenOtherNote:
        {
            entry_ref other;
            if (message->GetInt32("which", 0) == 1 && message->FindRef("refs", &other) == B_OK) {
                BMessage open(B_REFS_RECEIVED);
                open.AddRef("refs", &other);
                be_app->PostMessage(&open);
            }
            break;
        }
        case kMsgTextChoice:
        {
            // (closed without an answer: nothing is done, it is asked again when the text is to be stored)
            const int32 which = message->GetInt32("which", -1);
            fAskingText = false;
            if (fNoteText == NULL || which < 0)
                break;
            if (which == 1) {
                fNoteText->TakeFileText();
                RefreshProperties();
            } else {
                fNoteText->KeepMyText();
                SaveNoteText();
            }
            UpdateTitle();
            UpdateRevertButton();
            break;
        }
        case ShojiLinkLabel::kClicked:
        {
            // the label of a field was clicked (the homepage: the web browser; the location: the place enricher): what the field says now is followed
            const char* name = NULL;
            // (the place or the event of a context: no attribute, the context knows what its field shows)
            if (fContext != NULL && message->FindString("attribute", &name) == B_OK && fContext->OpenLinked(name))
                break;
            BTextControl* field = message->FindString("attribute", &name) == B_OK ? dynamic_cast<BTextControl*>(FindControl(name)) : NULL;
            if (name != NULL && shoji::LinkKindOf(name, fMimeType.String()) == shoji::kCitationsLink) {
                // (not what the field says: the relations of the file)
                shoji::OpenLink(shoji::kCitationsLink, "", fRef);
            } else if (field != NULL && message->GetBool("search", false)) {
                // the source of a Reference is not known yet: the web is searched for it, with the title as the form shows it now
                BTextControl* title = dynamic_cast<BTextControl*>(FindControl("dc:title"));
                shoji::SearchForSource(title != NULL ? title->Text() : "", fRef);
            } else if (field != NULL) {
                // (what is stored, not what is shown: the service of an account shows GitHub and stores https://github.com)
                BString value;
                if (!shoji::GetControlValue(field, &value))
                    value = field->Text();
                bool lookupStarted = false;
                shoji::OpenLink(shoji::LinkKindOf(name, fMimeType.String()), value.String(), fRef, &lookupStarted);
                // the place enricher works on its own: when the relation to the place appears in the file, the place is opened (the feedback that it was found and linked)
                fPendingPlace = lookupStarted ? value : BString();
            }
            break;
        }
        case B_NODE_MONITOR:
        {
            int32 opcode;
            const char* name;
            if (fNoteText != NULL && message->GetInt32("opcode", 0) == B_STAT_CHANGED) {
                if (fNoteText->FileChanged() == B_BUSY)
                    AskAboutNoteText();
                else
                    RefreshProperties();
            }
            if (message->FindInt32("opcode", &opcode) == B_OK && opcode == B_ATTR_CHANGED
                    && message->FindString("attr", &name) == B_OK) {
                // the thumbnail that was written after the window was opened is the picture now, and so is a new icon (the logo of the service of an account, which Robin
                // puts when the service is changed)
                if (strcmp(name, kAttrThumbnail) == 0 || strcmp(name, "BEOS:ICON") == 0 || strcmp(name, kAttrPageCount) == 0
                        || strcmp(name, sen::onto::papers::attr::kStatus) == 0)
                    RefreshPicture();
                if (!fPendingPlace.IsEmpty() && shoji::IsRelationAttribute(name) && shoji::OpenLinkedPlace(fRef, fPendingPlace.String()))
                    fPendingPlace = "";
                if (shoji::IsAccountsAttribute(name))
                    RefreshAccounts();
                if (shoji::IsPublicationsAttribute(name))
                    RefreshPublications();
                if (shoji::IsCitationsAttribute(name))
                    RefreshCitations();
                if (shoji::IsDescriptionsAttribute(name) || strcmp(name, "dc:description") == 0)
                    RefreshAbstract();
                ExternalChange(name);
            }
            break;
        }
        case ShojiListControl::kExternalAdd:
            // the publications are made by Paperboy: what is typed there is not kept
            if (strcmp(message->GetString("list", ""), "publications") == 0) {
                RefreshPublications();
                break;
            }
            // an account typed in the list of accounts (the hint: the service that the menu item named)
            AddAccount(message->GetString("text", ""), message->GetString("hint", ""));
            break;
        case ShojiListControl::kExternalEdit:
        {
            if (strcmp(message->GetString("list", ""), "publications") == 0) {
                RefreshPublications();
                break;
            }
            // the handle of an account was changed in the list
            BMessage data;
            if (message->FindMessage("data", &data) == B_OK)
                RenameAccount(data, message->GetString("text", ""));
            break;
        }
        case kMsgRefreshAccounts:
            RefreshAccounts();
            break;
        case ShojiListControl::kExternalOpen:
        case ShojiListControl::kExternalDelete:
        {
            BMessage data;
            if (message->FindMessage("data", &data) != B_OK)
                break;
            if (strcmp(message->GetString("list", ""), "publications") == 0) {
                if (message->what == ShojiListControl::kExternalOpen)
                    OpenPublication(data);
                else
                    RefreshPublications();
            } else if (message->what == ShojiListControl::kExternalOpen)
                OpenAccount(data);
            else
                RemoveAccount(data);
            break;
        }
        case kMsgExternalChoice:
        {
            // which: 0 keeps the change in the field, 1 takes the value of the file
            const char* name;
            int32 which = 0;
            if (message->FindString(SHOJI_FIELD_ATTR, &name) != B_OK)
                break;
            message->FindInt32("which", &which);
            fAsking.erase(name);
            if (which == 1)
                AdoptFileValue(name);
            break;
        }
        default:
            BWindow::MessageReceived(message);
            break;
    }
}

// Changes are stored when the control sends its message: a text control does that on Enter and, as Haiku has it, when the field is
// left (click elsewhere, Tab) with a text that is not the one it got the focus with; a check box on each click.
// A field keeps the focus when its window is left, so that, and closing the window, store the rest.
bool ShojiWindow::QuitRequested()
{
    return CommitAll() == B_OK;
}

void ShojiWindow::FrameResized(float width, float height)
{
    BWindow::FrameResized(width, height);
    AlignForm();
}

// The standard menu of an application: File with About, a separator and Quit (both go to the application, which shows the About window and quits).
BMenuBar* ShojiWindow::BuildMenuBar()
{
    BMenuBar* bar = new BMenuBar("menubar");
    BMenu* menu = new BMenu(B_TRANSLATE("File"));
    BMenuItem* about = new BMenuItem(B_TRANSLATE("About Shoji"), new BMessage(B_ABOUT_REQUESTED));
    about->SetTarget(be_app);
    menu->AddItem(about);
    BMenuItem* settings = new BMenuItem(B_TRANSLATE("Settings" B_UTF8_ELLIPSIS), new BMessage(kMsgShowSettings), ',');
    settings->SetTarget(be_app);
    menu->AddItem(settings);
    menu->AddSeparatorItem();
    BMenuItem* quit = new BMenuItem(B_TRANSLATE("Quit"), new BMessage(B_QUIT_REQUESTED), 'Q');
    quit->SetTarget(be_app);
    menu->AddItem(quit);
    bar->AddItem(menu);
    return bar;
}

// the height that the menu bar takes from the window (the form and the stripe are below it)
float ShojiWindow::MenuBarHeight() const
{
    return fMenuBar != NULL ? fMenuBar->MinSize().Height() + 1 : 0;
}

// the form with its button: what is centred
float ShojiWindow::BlockHeight() const
{
    return fEntityView->GetView()->ExplicitMaxSize().Height() + be_control_look->DefaultItemSpacing() + fRevertButton->PreferredSize().Height();
}

void ShojiWindow::FitForm()
{
    // the window is as high as its form needs, not a fixed height: for the picture, and for the form to be centred on the line of the picture
    // (a third of the height) with its margin above and the button below
    const float margin = sen::DialogMargin();
    const float formHeight = BlockHeight();
    const float needed = margin + formHeight + margin;
    // (centred on the line of the picture a form needs three times its half height and the margin: if that is much more than it needs, the form
    //  gets what it needs and stands a little lower than the picture, as a tall form has to)
    float aligned = 3 * (margin + formHeight / 2);
    if (aligned > needed * 1.35f)
        aligned = needed;
    const float pictureArea = margin * 2 + fPictureHeight;
    // The whole form is the most that the window shows below its menu bar: no empty space below it. A form that fits on the screen fixes the height (the window is
    // made wider or narrower only; nothing is scrolled, and the form does not move while the window is resized); a form that is higher than the screen gets what the
    // screen has, the rest is scrolled.
    const float formArea = ceilf(std::max(needed, std::max(aligned, pictureArea)));
    BScreen screen(this);
    const float screenHeight = std::max(screen.Frame().Height() - 120, 300.0f) - MenuBarHeight();
    const bool fits = formArea <= screenHeight;
    fScroller->SetHeightLimits(fits ? formArea : std::min(formArea, 120.0f), formArea);
    ResizeTo(Bounds().Width(), (fits ? formArea : screenHeight) + MenuBarHeight());
    AlignForm();
    if (fNoteText != NULL) {
        // a note: the editor takes what the window has, which can be made as high as one likes
        const float line = fNoteText->LineHeight();
        float front = 0;
        if (!fFrontRow->IsHidden(fFrontRow)) {
            front = fProperties->IsHidden(fProperties) ? fFrontHeader->PreferredSize().Height() : fProperties->Height();
            front += be_control_look->DefaultItemSpacing();
        }
        const float base = margin * 2 + formHeight + be_control_look->DefaultItemSpacing() * 2 + front + 4;
        fScroller->SetHeightLimits(std::min(base + kMinNoteLines * line, screenHeight), B_SIZE_UNLIMITED);
        ResizeTo(std::max(Bounds().Width(), be_plain_font->StringWidth("M") * 60), std::min(base + kNoteLines * line, screenHeight) + MenuBarHeight());
        AlignForm();
    }
    // (the form with the margins that AlignForm() gave it may ask a pixel more than reckoned: the window follows it, so no scroll bar is left for that pixel)
    const float panelHeight = ceilf(fPanel->MinSize().Height());
    if (fNoteText == NULL && fits && panelHeight > formArea && panelHeight <= screenHeight) {
        fScroller->SetHeightLimits(panelHeight, panelHeight);
        ResizeTo(Bounds().Width(), panelHeight + MenuBarHeight());
        AlignForm();
    }
}

// The fields are centred on the same line as the picture of the stripe (sen::StripePictureTop()), so that they line up with it however high the window is;
// a form that fills the window starts at the margin.
void ShojiWindow::AlignForm()
{
    if (fPanel == NULL || fEntityView == NULL || fEntityView->GetView() == NULL)
        return;

    const float margin = sen::DialogMargin();
    const float formHeight = BlockHeight();
    const float centre = sen::StripePictureTop(Bounds().Height() - MenuBarHeight(), fPictureHeight) + fPictureHeight / 2;

    // (a note starts at the top: the editor below the form fills the window)
    const float top = fNoteText != NULL ? margin : std::max(margin, floorf(centre - formHeight / 2));
    fPanel->GroupLayout()->SetInsets(0, top, margin, margin);
    if (fScroller != NULL)
        fScroller->Update();
}

void ShojiWindow::AddNoteText(BGroupView* panel)
{
    fNoteText = new ShojiNoteText(fRef);
    fNoteText->SetTarget(BMessenger(this));
    fProperties = new ShojiPropertyList("note:properties");
    fProperties->SetChangeTarget(BMessenger(this));
    fFrontHeader = new ShojiFoldHeader("note:fold", B_TRANSLATE_COMMENT("Meta", "the front matter of a note; short, it stands in the column of the labels"), new BMessage(kMsgFoldFront));
    // (in the two columns of the form above: the name beside the first line, the list where the fields are)
    fFrontHeader->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
    BGroupView* row = new BGroupView(B_HORIZONTAL, be_control_look->DefaultItemSpacing());
    row->GroupLayout()->AddView(fFrontHeader);
    row->GroupLayout()->AddView(fProperties);
    row->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
    panel->GroupLayout()->AddView(row);
    fFrontRow = row;
    BScrollView* scroll = new BScrollView("note:scroll", fNoteText, 0, false, true);
    scroll->SetExplicitMinSize(BSize(B_SIZE_UNSET, fNoteText->LineHeight() * kMinNoteLines));
    scroll->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNLIMITED));
    panel->GroupLayout()->AddView(scroll, 1.0f);
    fNoteScroll = scroll;
    const status_t status = fNoteText->Load();
    if (status != B_OK)
        ShowUserError("Note", "Couldn't read the note.", status);
    RefreshProperties();
    ShowFrontMatter();
    if (!fWritable) {
        fNoteText->MakeEditable(false);
        fProperties->SetEnabled(false);
    }
    AddShortcut('S', B_COMMAND_KEY, new BMessage(kMsgSaveText));
    AddShortcut('Z', B_COMMAND_KEY, new BMessage(B_UNDO), fNoteText);
}

// The front matter of a note is shown only if the settings of the journal ask for it (`meta_block`: none, folded or open); the arrow beside it opens and folds it.
void ShojiWindow::ShowFrontMatter(bool readSettings)
{
    if (fFrontHeader == NULL || fProperties == NULL || fFrontRow == NULL)
        return;
    const BString setting = readSettings ? BString(sen::note::SettingValue(sen::note::NoteSettingsText(), "meta_block").c_str()) : fMetaSetting;
    const bool shown = setting == "folded" || setting == "open";
    // (the setting says how the block starts; what was opened or folded by hand stays until the setting is changed)
    if (setting != fMetaSetting) {
        fMetaSetting = setting;
        fFrontHeader->SetValue(setting == "open" ? B_CONTROL_ON : B_CONTROL_OFF);
    }
    const bool open = shown && fFrontHeader->Value() == B_CONTROL_ON;
    // (IsHidden(view) tells of the view itself, also while the window is not yet shown)
    if (shown == fFrontRow->IsHidden(fFrontRow))
        shown ? fFrontRow->Show() : fFrontRow->Hide();
    if (open == fProperties->IsHidden(fProperties))
        open ? fProperties->Show() : fProperties->Hide();

    // the column of the labels of the form and this label are equally wide
    float width = fFrontHeader->ContentWidth();
    // (a form restored from its archive is a plain view with the grid as its layout, not a BGridView)
    BView* form = fEntityView == NULL ? NULL : fEntityView->GetView();
    BGridLayout* grid = form == NULL ? NULL : dynamic_cast<BGridLayout*>(form->GetLayout());
    if (grid != NULL) {
        // (for a cell that is covered by what spans both columns BGridLayout::ItemAt() returns a mark that is no item: only what is among the items is one)
        std::set<BLayoutItem*> items;
        BLayout* layout = grid;
        for (int32 i = 0; i < layout->CountItems(); i++)
            items.insert(layout->ItemAt(i));
        // (a list spans both columns and has its label inside: it is not a label itself)
        std::vector<ShojiListControl*> lists;
        for (int32 i = 0; i < grid->CountRows(); i++) {
            BLayoutItem* item = grid->ItemAt(0, i);
            BView* view = items.count(item) > 0 ? item->View() : NULL;
            if (view == NULL)
                continue;
            if (ShojiListControl* list = dynamic_cast<ShojiListControl*>(view)) {
                lists.push_back(list);
                width = std::max(width, list->LabelWidth());
            } else
                width = std::max(width, view->PreferredSize().Width());
        }
        grid->SetMinColumnWidth(0, shown ? width : B_SIZE_UNSET);
        for (ShojiListControl* list : lists)
            list->SetLabelWidth(shown ? width : list->LabelWidth());
        grid->InvalidateLayout();
    }
    fFrontHeader->SetExplicitMinSize(BSize(width, B_SIZE_UNSET));
    fFrontHeader->SetExplicitMaxSize(BSize(width, B_SIZE_UNSET));
}

status_t ShojiWindow::SaveNoteText()
{
    if (fNoteText == NULL)
        return B_OK;
    const status_t status = fNoteText->Save();
    if (status == B_BUSY)
        AskAboutNoteText();
    else if (status != B_OK)
        ShowUserError("Note", "Couldn't save the note.", status);
    UpdateTitle();
    UpdateRevertButton();
    return status;
}

// does not block the window; the answer comes back as a message
void ShojiWindow::AskAboutNoteText()
{
    if (fAskingText)
        return;
    fAskingText = true;
    BAlert* alert = new BAlert("Note modified externally", B_TRANSLATE("This note was modified outside of Shoji while you were editing it."),
        B_TRANSLATE("Keep my version"), B_TRANSLATE("Load new version"), NULL, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
    alert->SetShortcut(0, B_ESCAPE);
    // (no default: it may come up in the middle of typing, and Enter must not answer it)
    alert->SetDefaultButton(NULL);
    alert->Go(new BInvoker(new BMessage(kMsgTextChoice), this));
}

// the keys of front matter that say what an attribute says
static const struct {
    const char* key;
    const char* attribute;
} kFrontMatterKeys[] = {
    {"title", "dc:title"},
    {"date", "dc:date"},
    {"kind", "SEN:entryKind"},
    {"tags", "dc:subject"},
    {"keywords", "dc:subject"},
};

void ShojiWindow::RefreshProperties()
{
    if (fProperties == NULL || fNoteText == NULL)
        return;
    std::vector<ShojiPropertyList::Property> rows;
    for (const sen::note::Property& property : sen::note::Properties(fNoteText->Front())) {
        ShojiPropertyList::Property row;
        row.key = property.key.c_str();
        row.value = property.value.c_str();
        row.editable = property.editable;
        rows.push_back(row);
    }
    fProperties->SetProperties(rows);
}

void ShojiWindow::PropertyChanged(const BMessage& change)
{
    if (fNoteText == NULL)
        return;
    const BString op = change.GetString("op", "");
    BString key = change.GetString("key", "");
    std::string front = fNoteText->Front();
    if (op == "set")
        front = sen::note::SetProperty(front, key.String(), change.GetString("value", ""));
    else if (op == "rename") {
        front = sen::note::RenameProperty(front, key.String(), change.GetString("name", ""));
        key = change.GetString("name", "");
    } else if (op == "remove")
        front = sen::note::RemoveProperty(front, key.String());
    fNoteText->SetFront(front);
    SaveNoteText();
    RefreshProperties();

    // (a removed key leaves the attribute as it is)
    if (op == "remove")
        return;
    for (const auto& mirrored : kFrontMatterKeys) {
        if (key.ICompare(mirrored.key) != 0)
            continue;
        const ShojiAttribute* attr = FindAttribute(mirrored.attribute);
        BView* view = FindControl(mirrored.attribute);
        if (attr == NULL || !attr->editable || view == NULL)
            break;
        BString value;
        for (const sen::note::Property& property : sen::note::Properties(front)) {
            if (key.ICompare(property.key.c_str()) == 0)
                value = property.value.c_str();
        }
        if (attr->list.isList)
            value = sen::list::Join(sen::note::SplitTags(value.String()), attr->list.separator).c_str();
        if (value.IsEmpty())
            break;
        shoji::SetControlValue(view, value.String());
        Commit(mirrored.attribute);
        break;
    }
}

// an attribute was stored: a key of the front matter that says the same follows (none is added)
void ShojiWindow::SyncFrontMatter(const char* attribute, const BString& value)
{
    std::string front = fNoteText->Front();
    const ShojiAttribute* attr = FindAttribute(attribute);
    for (const auto& mirrored : kFrontMatterKeys) {
        if (strcmp(mirrored.attribute, attribute) != 0 || !sen::note::HasProperty(front, mirrored.key))
            continue;
        BString text(value);
        if (attr != NULL && attr->list.isList)
            text = sen::note::JoinTags(sen::list::Split(value.String(), attr->list.separator)).c_str();
        front = sen::note::SetProperty(front, mirrored.key, text.String());
    }
    if (front == fNoteText->Front())
        return;
    fNoteText->SetFront(front);
    SaveNoteText();
    RefreshProperties();
}

// does not block the window: the answer comes back as a message
void ShojiWindow::AskToApplyTemplate()
{
    BString text(B_TRANSLATE("Apply the template for this kind of note?\n\nEverything you've written will be kept."));
    // (with several templates of the kind the plugin asks which one, so the button says that there is more to come)
    const BString kind(fValues.GetString(sen::onto::journal::attr::kEntryKind, "log"));
    int32 ofKind = 0;
    for (const sen::note::Template& each : sen::note::LoadTemplates())
        ofKind += each.use && each.kind == kind.String() ? 1 : 0;
    BAlert* alert = new BAlert(B_TRANSLATE("Template"), text.String(), B_TRANSLATE("Keep note as is"),
        ofKind > 1 ? B_TRANSLATE("Apply template" B_UTF8_ELLIPSIS) : B_TRANSLATE("Apply template"), NULL,
        B_WIDTH_AS_USUAL, B_IDEA_ALERT);
    alert->SetShortcut(0, B_ESCAPE);
    alert->Go(new BInvoker(new BMessage(kMsgApplyTemplate), this));
}

void ShojiWindow::AskNoteHelper(uint32 what)
{
    if (fNoteText == NULL || fNoteHelper.IsEmpty() || !fNoteText->IsEditable())
        return;
    BMessage request(what);
    request.AddString("text", fNoteText->Note().c_str());
    request.AddString("date", fValues.GetString(sen::onto::journal::attr::kDate, ""));
    request.AddString("kind", fValues.GetString(sen::onto::journal::attr::kEntryKind, "log"));
    request.AddString("title", fValues.GetString("dc:title", ""));
    request.AddString("name", fRef.name);
    request.AddString("fromDate", fFromDate);
    request.AddString("fromKind", fFromKind);
    BString usedTemplate;
    BNode(&fRef).ReadAttrString(sen::onto::journal::attr::kTemplateUsed, &usedTemplate);
    request.AddString("fromTemplate", usedTemplate);
    request.AddMessenger("reply_to", BMessenger(this));
    status_t result = be_roster->Launch(fNoteHelper.String(), &request);
    if (result != B_OK && result != B_ALREADY_RUNNING)
        ShowUserError("Note", "Couldn't start the Notes plugin.", result);
}

void ShojiWindow::NoteAnswered(const BMessage& answer)
{
    const uint32 request = (uint32) answer.GetInt32("request", 0);
    // (no template was chosen: the text stays, and what follows the kind follows it)
    if (request == sensei::cmd::kNoteTemplate && answer.GetInt32("result", B_ERROR) == B_CANCELED) {
        AskNoteHelper(sensei::cmd::kNoteMoved);
        return;
    }
    if (fNoteText == NULL || answer.GetInt32("result", B_ERROR) != B_OK)
        return;
    static const struct {
        const char* field;
        const char* attribute;
    } kAnswered[] = {{"title", "dc:title"}, {"tags", "dc:subject"}};
    for (const auto& answered : kAnswered) {
        const char* value;
        const ShojiAttribute* attr = FindAttribute(answered.attribute);
        if (answer.FindString(answered.field, &value) == B_OK && attr != NULL && attr->editable) {
            shoji::SetControlValue(FindControl(answered.attribute), value);
            Commit(answered.attribute);
        }
    }
    const char* applied;
    if (answer.FindString("template", &applied) == B_OK && applied[0] != '\0') {
        BNode node(&fRef);
        const BString used(applied);
        node.WriteAttrString(sen::onto::journal::attr::kTemplateUsed, &used);
    }
    const char* text;
    if (answer.FindString("text", &text) == B_OK) {
        fNoteText->SetNote(text);
        SaveNoteText();
        RefreshProperties();
    }
    const char* name;
    if (answer.FindString("name", &name) == B_OK)
        RenameNote(name);
    // (the template is applied: now the title and the name of the file follow)
    if (request == sensei::cmd::kNoteTemplate)
        AskNoteHelper(sensei::cmd::kNoteMoved);
    UpdateTitle();
    UpdateRevertButton();
}

// the file of the note gets another name; an entry that has it already is not touched, and offered to be opened
void ShojiWindow::RenameNote(const char* name)
{
    BEntry entry(&fRef);
    BDirectory folder;
    if (entry.InitCheck() != B_OK || entry.GetParent(&folder) != B_OK)
        return;
    BEntry other(&folder, name);
    if (other.Exists()) {
        entry_ref ref;
        if (other.GetRef(&ref) != B_OK)
            return;
        BString text(B_TRANSLATE("An entry named '%name%' already exists. Open it?"));
        text.ReplaceAll("%name%", name);
        BAlert* alert = new BAlert(B_TRANSLATE("Entry"), text.String(), B_TRANSLATE("Not now"), B_TRANSLATE("Open"));
        alert->SetShortcut(0, B_ESCAPE);
        BMessage* open = new BMessage(kMsgOpenOtherNote);
        open->AddRef("refs", &ref);
        alert->Go(new BInvoker(open, this));
        return;
    }
    status_t result = entry.Rename(name);
    if (result == B_OK)
        result = entry.GetRef(&fRef);
    if (result != B_OK) {
        ShowUserError("Note", "Couldn't rename the file.", result);
        return;
    }
    fNoteText->SetFile(fRef);
    UpdateTitle();
    UpdateRevertButton();
}

void ShojiWindow::ShowNoteSettings()
{
    if (fNoteSettings.IsValid()) {
        fNoteSettings.SendMessage(ShojiPluginSettingsWindow::kShow);
        return;
    }
    ShojiPluginSettingsWindow* window = new ShojiPluginSettingsWindow(fNoteHelper.String(), B_TRANSLATE("Journal settings"), Frame());
    fNoteSettings = BMessenger(window);
    window->Show();
}

void ShojiWindow::SendBound(const char* attribute)
{
    BMessage bound;
    for (int32 i = 0; fEntityView->Bindings().FindMessage(SHOJI_FIELD_ON_COMMIT, i, &bound) == B_OK; i++) {
        if (strcmp(bound.GetString(SHOJI_FIELD_ON_COMMIT_ATTR, ""), attribute) != 0)
            continue;
        const BString target = bound.GetString(SHOJI_FIELD_ON_COMMIT_TARGET, "");
        bound.RemoveName(SHOJI_FIELD_ON_COMMIT_ATTR);
        bound.RemoveName(SHOJI_FIELD_ON_COMMIT_TARGET);
        bound.AddRef("refs", &fRef);
        // (not waited for: what comes of it arrives as a change of the file)
        BMessenger(target.String()).SendMessage(&bound, (BHandler*)NULL, 500000);
    }
}

void ShojiWindow::WindowActivated(bool active)
{
    BWindow::WindowActivated(active);
    if (!active)
        CommitAll();
    else {
        if (fContext != NULL)
            fContext->Reload();
        RefreshAbstract();     // (it may have been edited in its own window meanwhile)
        ShowFrontMatter();     // (the settings of the journal may have been changed)
        if (fNoteText != NULL && fNoteText->FileChanged() == B_BUSY)
            AskAboutNoteText();
    }
}

void ShojiWindow::RefreshAbstract()
{
    BTextControl* field = dynamic_cast<BTextControl*>(FindControl(shoji::kAbstractField));
    if (field == NULL)
        return;
    const BString text = shoji::ReadAbstract(fRef);
    fValues.RemoveName(shoji::kAbstractField);
    fValues.AddString(shoji::kAbstractField, text);
    if (text != field->Text())
        field->SetText(text.String());
    // (the label asks again whether there is a file to open)
    SetLinkFile(fEntityView->GetView(), fRef);
}

bool ShojiWindow::IsFileWritable() const
{
    BVolume volume(fRef.device);
    if (volume.InitCheck() != B_OK || volume.IsReadOnly() || !volume.KnowsAttr())
        return false;

    BPath path(&fRef);
    return path.InitCheck() == B_OK && access(path.Path(), W_OK) == 0;
}

// Collects the viewable attributes of the MIME type and its supertype, and their values in the file (if the type has none to show: the attributes of the file).
status_t ShojiWindow::LoadAttributes(const BMessage* mimeAttrInfo, const BMessage* superTypeAttrInfo)
{
    shoji::AttributesFromMimeInfo(*mimeAttrInfo, &fAttrs);
    shoji::AttributesFromMimeInfo(*superTypeAttrInfo, &fAttrs);

    BNode node(&fRef);
    status_t result = node.InitCheck();
    if (result != B_OK)
        return result;

    // a type that has nothing to show (a text or Markdown file): what the file has
    const bool declared = std::any_of(fAttrs.begin(), fAttrs.end(), [](const ShojiAttribute& attr) { return attr.viewable; });
    if (!declared)
        shoji::AttributesOfFile(node, &fAttrs);

    // every file has a semantic type to show (a template names the row; the generated form shows it if the type declares it): META:TYPE
    const bool declaresType = std::any_of(fAttrs.begin(), fAttrs.end(), [](const ShojiAttribute& attr) { return attr.name == sen::attr::kType; });
    if (!declaresType) {
        ShojiAttribute semantic;
        semantic.name = sen::attr::kType;
        semantic.label = B_TRANSLATE("Semantic Type");
        semantic.type = B_MIME_STRING_TYPE;
        semantic.viewable = false;
        semantic.editable = true;
        fAttrs.push_back(semantic);
    }

    // the abstract of a work is not an attribute of it but a file that describes it: shown, never written
    if (fMimeType == sen::onto::papers::mime::kReference || fMimeType == sen::onto::papers::mime::kScientificPaper) {
        ShojiAttribute abstract;
        abstract.name = shoji::kAbstractField;
        abstract.label = B_TRANSLATE("Abstract");
        abstract.description = B_TRANSLATE("The work's abstract, stored as its own file alongside it. Click the label to open it.");
        abstract.type = B_STRING_TYPE;
        abstract.viewable = true;
        abstract.editable = false;
        fAttrs.push_back(abstract);
    }

    for (ShojiAttribute& attr : fAttrs) {
        if (attr.name == shoji::kAbstractField) {
            fValues.AddString(attr.name.String(), shoji::ReadAbstract(fRef));
            continue;
        }
        BString text;
        result = shoji::LoadAttribute(node, &attr, &text);
        if (result == B_OK) {
            fValues.AddString(attr.name.String(), text);
        } else if (result != B_ENTRY_NOT_FOUND) {
            // unsupported or unreadable value: shown, but never overwritten
            attr.editable = false;
        }
        // an entity that was never given a semantic type is what its own type says (a person, an institution): that is shown, as it is, and not stored
        if (attr.name == sen::attr::kType && !fValues.HasString(attr.name.String()) && fMimeType.StartsWith("entity/")) {
            fValues.AddString(attr.name.String(), fMimeType);
            attr.editable = false;
        }
        if (!shoji::IsSupportedType(attr.type) || !fWritable)
            attr.editable = false;

        // what to go back to
        if (attr.editable) {
            ShojiAttributeSnapshot snapshot;
            if (shoji::SnapshotAttribute(node, attr.name.String(), &snapshot) == B_OK)
                fOriginal[attr.name.String()] = snapshot;
            else
                attr.editable = false;
        }
    }

    return B_OK;
}

// controls are named after the attribute they show, whether they come from a template or are generated.
void ShojiWindow::ConnectControls()
{
    for (const ShojiAttribute& attr : fAttrs) {
        if (!attr.editable)
            continue;

        BMessage* commit = new BMessage(SHOJI_MSG_ATTR_COMMIT);
        commit->AddString(SHOJI_FIELD_ATTR, attr.name.String());

        BView* view = FindControl(attr.name.String());
        if (BTextControl* textControl = dynamic_cast<BTextControl*>(view)) {
            BMessage* edited = new BMessage(SHOJI_MSG_ATTR_EDITED);
            edited->AddString(SHOJI_FIELD_ATTR, attr.name.String());

            textControl->SetModificationMessage(edited);
            textControl->SetMessage(commit);
            textControl->SetTarget(this);

            // an attribute that has common values (the kinds of an event, in the ontology) gets the list that follows what is typed; other text is taken if the ontology allows it
            sen::attrvalues::Values values;
            // (the access levels are declared once, at the supertype of the entities)
            if (sen::attrvalues::Load(fMimeType.String(), attr.name.String(), &values)
                    || (attr.name == sen::access::kAttribute && sen::attrvalues::Load("entity", attr.name.String(), &values))) {
                BMessage* chosen = new BMessage(SHOJI_MSG_CHOSEN);
                chosen->AddString(SHOJI_FIELD_ATTR, attr.name.String());
                sen::FilterPopUpMenu* menu = new sen::FilterPopUpMenu(attr.name.String(), chosen);
                menu->SetValues(values);
                menu->SetTargetForChoice(this);
                // how a thing repeats: the list ends with `Custom...`, the window for every N weeks, the weekdays and how long
                if (sen::recurrence::IsWordsAttribute(attr.name.String()))
                    menu->SetExtraItem(B_TRANSLATE("Custom" B_UTF8_ELLIPSIS), BMessenger(this), BMessage(SHOJI_MSG_REPEAT_PICKER));
                menu->AttachTo(textControl->TextView());
                fFilterMenus.push_back(menu);
                // (values that stand for what is stored: the service of an account is shown as Bluesky, stored as https://bsky.app)
                shoji::SetStoredForms(textControl, values);
                fStoredFormFields.push_back(textControl);
            }
        } else if (BCheckBox* checkBox = dynamic_cast<BCheckBox*>(view)) {
            checkBox->SetMessage(commit);
            checkBox->SetTarget(this);
        } else if (ShojiDateTimeControl* dateTime = dynamic_cast<ShojiDateTimeControl*>(view)) {
            // the day or the time that is typed is not complete yet (the title shows the change); Enter, leaving the field, the calendar and All day complete it
            BMessage* edited = new BMessage(SHOJI_MSG_ATTR_EDITED);
            edited->AddString(SHOJI_FIELD_ATTR, attr.name.String());
            dateTime->SetModificationMessage(edited);
            dateTime->SetMessage(commit);
            dateTime->SetTarget(this);
        } else if (ShojiDateControl* date = dynamic_cast<ShojiDateControl*>(view)) {
            // every change of the date is complete
            date->SetMessage(commit);
            date->SetTarget(this);
        } else if (ShojiListControl* list = dynamic_cast<ShojiListControl*>(view)) {
            BMessage* edited = new BMessage(SHOJI_MSG_ATTR_EDITED);
            edited->AddString(SHOJI_FIELD_ATTR, attr.name.String());

            list->SetModificationMessage(edited);
            list->SetMessage(commit);
            list->SetTarget(this);
        } else {
            delete commit;
        }
    }
}

void ShojiWindow::ApplyReadOnly()
{
    for (const ShojiAttribute& attr : fAttrs) {
        if (attr.editable)
            continue;
        if (BControl* control = dynamic_cast<BControl*>(FindControl(attr.name.String())))
            shoji::SetControlEditable(control, false);
    }
}

BView* ShojiWindow::FindControl(const char* name)
{
    return fEntityView != NULL ? fEntityView->GetView()->FindView(name) : NULL;
}

const ShojiAttribute* ShojiWindow::FindAttribute(const char* name) const
{
    for (const ShojiAttribute& attr : fAttrs) {
        if (attr.name == name)
            return &attr;
    }
    return NULL;
}

// does the control differ from what the file has?
bool ShojiWindow::HasChanged(const char* name)
{
    BString text;
    if (!shoji::GetControlValue(FindControl(name), &text))
        return false;

    BString stored;
    fValues.FindString(name, &stored);
    return text != stored;
}

// stores the value of the control in the attribute and shows what has been stored.
// --- the end of a thing is not before its start: a day, or a day with a time of day ("2026-12-24", "2026-12-24 18:30:00"), as the seconds of a calendar without time zones (no summer time: a length is kept)

namespace {

long long DaysFromCivil(long long y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}

void CivilFromDays(long long z, int* year, int* month, int* day)
{
    z += 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const long long y = (long long)yoe + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    *day = (int)(doy - (153 * mp + 2) / 5 + 1);
    *month = (int)(mp < 10 ? mp + 3 : mp - 9);
    *year = (int)(y + (*month <= 2));
}

/** false if the text is no day (a fuzzy value, empty): then nothing is compared */
bool ParseMoment(const BString& text, long long* seconds, bool* hasTime)
{
    int year, month, day, hour = 0, minute = 0, second = 0, used = 0;
    if (sscanf(text.String(), "%d-%d-%d%n", &year, &month, &day, &used) < 3 || month < 1 || month > 12 || day < 1 || day > 31)
        return false;
    *hasTime = false;
    if (text.String()[used] == ' ') {
        if (sscanf(text.String() + used + 1, "%d:%d:%d", &hour, &minute, &second) < 2)
            return false;
        *hasTime = true;
    } else if (text.String()[used] != '\0')
        return false;
    *seconds = DaysFromCivil(year, (unsigned)month, (unsigned)day) * 86400 + hour * 3600 + minute * 60 + second;
    return true;
}

BString FormatMoment(long long seconds, bool withTime)
{
    long long days = seconds >= 0 ? seconds / 86400 : -((-seconds + 86399) / 86400);
    const long long rest = seconds - days * 86400;
    int year, month, day;
    CivilFromDays(days, &year, &month, &day);
    BString text;
    if (withTime)
        text.SetToFormat("%04d-%02d-%02d %02d:%02d:%02d", year, month, day, (int)(rest / 3600), (int)(rest % 3600 / 60), (int)(rest % 60));
    else
        text.SetToFormat("%04d-%02d-%02d", year, month, day);
    return text;
}

}	// namespace

status_t ShojiWindow::Commit(const char* name)
{
    fDirty.erase(name);
    UpdateTitle();
    UpdateRevertButton();

    const ShojiAttribute* attr = FindAttribute(name);
    BView* view = FindControl(name);
    BString text;
    if (attr == NULL || !attr->editable || !shoji::GetControlValue(view, &text))
        return B_OK;

    BString stored;
    fValues.FindString(name, &stored);
    if (text == stored)
        return B_OK;

    // the end is not before the start: an end that is typed before the start becomes the start; a start that is moved past the end takes the end with it (it keeps the length that the
    // event had, as a calendar does)
    BString followedEnd;
    const bool isStart = strcmp(name, "schema:startDate") == 0;
    if (isStart || strcmp(name, "schema:endDate") == 0) {
        BView* otherView = FindControl(isStart ? "schema:endDate" : "schema:startDate");
        BString other;
        long long mine, theirs;
        bool mineTime, theirsTime;
        if (otherView != NULL && shoji::GetControlValue(otherView, &other) && ParseMoment(text, &mine, &mineTime) && ParseMoment(other, &theirs, &theirsTime)
                && (isStart ? theirs < mine : mine < theirs)) {
            if (isStart) {
                BString oldStart, oldEnd;
                long long was, wasEnd;
                bool wasTime, wasEndTime;
                fValues.FindString("schema:startDate", &oldStart);
                fValues.FindString("schema:endDate", &oldEnd);
                const long long length = ParseMoment(oldStart, &was, &wasTime) && ParseMoment(oldEnd, &wasEnd, &wasEndTime) && wasEnd >= was ? wasEnd - was : 0;
                followedEnd = FormatMoment(mine + length, mineTime || theirsTime);
                shoji::SetControlValue(otherView, followedEnd.String());
            } else {
                text = other;
                shoji::SetControlValue(view, text.String());
                if (text == stored)
                    return B_OK;
            }
        }
    }

    // (what the note was before: its plugin is asked what follows a change of these)
    const bool dayOrKind = fNoteText != NULL && !fNoteHelper.IsEmpty()
        && (strcmp(name, sen::onto::journal::attr::kDate) == 0 || strcmp(name, sen::onto::journal::attr::kEntryKind) == 0);
    if (dayOrKind) {
        fFromDate = fValues.GetString(sen::onto::journal::attr::kDate, "");
        fFromKind = fValues.GetString(sen::onto::journal::attr::kEntryKind, "log");
    }

    BNode node(&fRef);
    status_t result = node.InitCheck();
    if (result == B_OK)
        result = shoji::StoreAttribute(node, *attr, text.String());
    if (result != B_OK) {
        // back to what the file has, so that the view does not claim a value that is not there
        shoji::SetControlValue(view, stored.String());
        ShowUserEditError(*attr, result);
        return result;
    }

    // read it back: the stored form can differ from the typed one (7 for 007, the form of a date)
    ShojiAttribute reread(*attr);
    BString current;
    result = shoji::LoadAttribute(node, &reread, &current);
    if (result == B_OK || result == B_ENTRY_NOT_FOUND) {
        shoji::SetControlValue(view, current.String());
        fValues.RemoveName(name);
        if (result == B_OK)
            fValues.AddString(name, current);
    }
    UpdateRevertButton();
    SendBound(name);
    if (fNoteText != NULL)
        SyncFrontMatter(name, current);
    if (dayOrKind) {
        const bool otherKind = strcmp(name, sen::onto::journal::attr::kEntryKind) == 0
            && (current == "log" || current == "reflection" || current == "plan" || current == "spark");
        if (otherKind)
            AskToApplyTemplate();
        else
            AskNoteHelper(sensei::cmd::kNoteMoved);
    }

    // the end that moved with the start is stored as it is typed
    if (!followedEnd.IsEmpty())
        Commit("schema:endDate");

    // the handle or the service of an account: the page of its profile and its icon follow them (the service that was chosen is kept; a handle that was typed and does not look
    // like one of that service is said, not changed)
    if (strcmp(name, sen::onto::people::attr::kAccountName) == 0 || strcmp(name, sen::onto::people::attr::kAccountService) == 0) {
        if (strcmp(name, sen::onto::people::attr::kAccountName) == 0 && fMimeType == sen::onto::people::mime::kAccount) {
            BString service;
            node.ReadAttrString(sen::onto::people::attr::kAccountService, &service);
            WarnIfHandleDoesNotFit(current.String(), service.String());
        }
        WireAccount();
    }

    return B_OK;
}

// Robin, the person enricher, makes the page of the profile of an Account file from its handle and its service (and gives it the logo of the service); the fields follow when it has
// written them. (Nothing is said if Robin is not there: the page is not made then.)
void ShojiWindow::WireAccount()
{
    if (fMimeType == sen::onto::people::mime::kAccount)
        WireAccount(fRef);
}

void ShojiWindow::WireAccount(const entry_ref& account)
{
    BMessage wire(B_REFS_RECEIVED);
    wire.AddRef("refs", &account);
    be_roster->Launch(kRobinSignature, &wire);
}

// A handle that does not look like one of the service of its account: the user is asked to check the service (both are kept as they are, the user may know better).
void ShojiWindow::WarnIfHandleDoesNotFit(const char* handle, const char* service)
{
    if (shoji::HandleFitsService(handle, service))
        return;
    BString text(B_TRANSLATE("This doesn't look like a %service% handle. Please check that the right service is selected."));
    text.ReplaceAll("%service%", shoji::ServiceLabel(service));
    BAlert* alert = new BAlert(B_TRANSLATE("Account"), text.String(), B_TRANSLATE("OK"), NULL, NULL, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
    alert->SetFlags(alert->Flags() | B_CLOSE_ON_ESCAPE);
    alert->Go(NULL);
}

// The handle of an account of the person was changed in the list: the Account file gets it, Robin makes the page of the profile again (and the service, if the handle names its
// own: x.com/alice), and the list shows what the file says once that is done.
void ShojiWindow::RenameAccount(const BMessage& data, const char* handle)
{
    entry_ref ref;
    if (!fWritable || handle == NULL || handle[0] == '\0' || data.FindRef("ref", &ref) != B_OK)
        return;
    BNode node(&ref);
    status_t result = node.InitCheck();
    if (result == B_OK) {
        const ssize_t written = node.WriteAttr(sen::onto::people::attr::kAccountName, B_STRING_TYPE, 0, handle, strlen(handle) + 1);
        result = written < 0 ? (status_t)written : B_OK;
    }
    if (result != B_OK) {
        ShowUserError("Change account", "Couldn't save the handle to the account.", result);
        RefreshAccounts();
        return;
    }
    WarnIfHandleDoesNotFit(handle, data.GetString("service", ""));
    WireAccount(ref);
    // (the file of the account is not watched here: the list reads it again when Robin has had the time to write it)
    BMessageRunner::StartSending(BMessenger(this), new BMessage(kMsgRefreshAccounts), 1500000, 1);
}

// puts all attributes back as the file had them when it was opened
void ShojiWindow::Revert()
{
    fDirty.clear();
    fAutoNamed.clear();

    BNode node(&fRef);
    status_t result = node.InitCheck();

    for (const ShojiAttribute& attr : fAttrs) {
        std::map<std::string, ShojiAttributeSnapshot>::const_iterator original = fOriginal.find(attr.name.String());
        if (original == fOriginal.end())
            continue;

        if (result == B_OK && !shoji::SnapshotMatches(node, attr.name.String(), original->second)) {
            status_t status = shoji::RestoreAttribute(node, attr.name.String(), original->second);
            if (status != B_OK)
                ShowUserEditError(attr, status);
            else
                SendBound(attr.name.String());
        }

        // show what the file has now
        ShojiAttribute reread(attr);
        BString text;
        status_t status = shoji::LoadAttribute(node, &reread, &text);
        if (status == B_OK || status == B_ENTRY_NOT_FOUND) {
            shoji::SetControlValue(FindControl(attr.name.String()), text.String());
            fValues.RemoveName(attr.name.String());
            if (status == B_OK)
                fValues.AddString(attr.name.String(), text);
        }
    }
    RememberNames();
    if (fNoteText != NULL) {
        if (fNoteText->Revert() != B_OK)
            ShowUserError("Note", "Couldn't restore the note text.", B_ERROR);
        RefreshProperties();
        if (fOpenedName != fRef.name)
            RenameNote(fOpenedName.String());
    }
    UpdateTitle();
    UpdateRevertButton();
    // (the page and the icon of an account are not attributes of the form: they follow the handle and the service that are back)
    WireAccount();
}

// The user typed an account of the person: Robin makes the Account file beside the person and relates it (it says what is wrong, and the row follows when the relation is stored).
void ShojiWindow::AddAccount(const char* account, const char* service)
{
    BMessage add(B_REFS_RECEIVED);
    add.AddRef("refs", &fRef);
    add.AddString("account", account);
    add.AddString("service", service);
    status_t result = be_roster->Launch(kRobinSignature, &add);
    if (result == B_ALREADY_RUNNING)
        result = B_OK;
    if (result != B_OK)
        ShowUserError("Add account", "Couldn't start Robin to add this account. Install the sen_plugin_person_enricher package.", result);
}

// The accounts that the person holds (the first list of the column of lists of a person): read from the relations of the file. The template has a text field named "accounts"
// in its place, which is replaced by the list the first time.
void ShojiWindow::RefreshAccounts()
{
    if (fEntityView == NULL || fEntityView->GetView() == NULL)
        return;
    BView* view = fEntityView->GetView()->FindView("accounts");
    ShojiListControl* list = dynamic_cast<ShojiListControl*>(view);
    if (list == NULL) {
        BTextControl* placeholder = dynamic_cast<BTextControl*>(view);
        BView* parent = placeholder != NULL ? placeholder->Parent() : NULL;
        BLayout* layout = parent != NULL ? parent->GetLayout() : NULL;
        const int32 index = layout != NULL ? layout->IndexOfView(placeholder) : -1;
        if (index < 0 || !layout->RemoveView(placeholder))
            return;
        list = new ShojiListControl("accounts", ';');
        list->SetExternalTarget(BMessenger(this));
        // (New > the services whose plain names are told apart only by the service; the others say it by their form)
        list->SetAnyChoiceLabel(B_TRANSLATE("Handle or address" B_UTF8_ELLIPSIS));
        list->AddChoice("Bluesky" B_UTF8_ELLIPSIS, "bluesky");
        list->AddChoice("GitHub" B_UTF8_ELLIPSIS, "github");
        list->AddChoice("X" B_UTF8_ELLIPSIS, "x");
        layout->AddView(index, list);
        delete placeholder;
        list->SetFillsHeight(FormColumns::InListColumn(list));
        // the help: what an account is (the type of the relation says it), and what can be typed
        // (one short sentence, as every field help: how a list is used is the same in every list)
        BString help(B_TRANSLATE("Online accounts for this person (Bluesky, Mastodon, GitHub, X, Matrix, etc.)."));
        shoji::SetFieldHelp(list, help.String());
        BString labelName("accounts:label");
        shoji::SetFieldHelp(fEntityView->GetView()->FindView(labelName.String()), help.String());
        FormColumns::Balance(fEntityView->GetView());
    }
    list->SetEnabled(fWritable);

    font_height height;
    be_plain_font->GetHeight(&height);
    const float iconSize = std::max(16.0f, floorf(height.ascent + height.descent));
    std::vector<shoji::AccountEntry> accounts;
    shoji::ReadAccounts(fRef, iconSize, &accounts);
    std::vector<ShojiListControl::Entry> entries;
    for (shoji::AccountEntry& account : accounts) {
        ShojiListControl::Entry entry;
        entry.text = account.name;
        entry.icon = account.icon;
        entry.tip = shoji::ServiceLabel(account.service.String());
        if (!account.profile.IsEmpty())
            entry.tip << "\n" << account.profile;
        entry.data.AddString("id", account.id);
        entry.data.AddRef("ref", &account.file);
        entry.data.AddString("profile", account.profile);
        entry.data.AddString("service", account.service);
        entries.push_back(entry);
    }
    list->SetEntries(entries);
    if (fScroller != NULL)
        fScroller->Update();
}

// The tooltip of the count of citations, "Cited 536 times (0 local), cites 55 works (23 local)": how often the sources count the work as cited and how many works it
// cites, each with how many of them are files here.
BString ShojiWindow::CitationsHelp()
{
    int32 citedByHere = 0, listedOnly = 0;
    const int32 linked = shoji::CountCitations(fRef, &citedByHere, &listedOnly);
    const int32 cites = linked - citedByHere;

    // (one text for one and one for more; the sources can know of fewer citing works than there are here)
    const auto part = [](const char* one, const char* more, int32 total, int32 here) {
        BString text(total == 1 ? one : more), number, local;
        number << total;
        local << here;
        text.ReplaceFirst("%total%", number);
        text.ReplaceFirst("%local%", local);
        return text;
    };

    BString help;
    int32 counted = 0;
    BNode node(&fRef);
    const bool known = node.ReadAttr(sen::onto::papers::attr::kCitationCount, B_INT32_TYPE, 0, &counted, sizeof(counted)) == (ssize_t)sizeof(counted);
    if (known || citedByHere > 0)
        help = part(B_TRANSLATE("Cited %total% time (%local% local)"), B_TRANSLATE("Cited %total% times (%local% local)"), std::max(counted, citedByHere), citedByHere);
    // (what it cites is only known once the citations were worked out)
    if (cites > 0) {
        if (!help.IsEmpty())
            help << ", ";
        help << part(B_TRANSLATE("cites %total% work (%local% local)"), B_TRANSLATE("cites %total% works (%local% local)"), cites, cites - listedOnly);
    }
    return help;
}

// (not SetFieldHelp(), which adds to what a view says already: the description of the attribute is the help of the label)
static void SetTipOfAll(BView* view, const char* tip)
{
    view->SetToolTip(tip);
    for (int32 i = 0; BView* child = view->ChildAt(i); i++)
        SetTipOfAll(child, tip);
}

void ShojiWindow::RefreshCitations()
{
    if (fMimeType != sen::onto::papers::mime::kReference && fMimeType != sen::onto::papers::mime::kScientificPaper)
        return;
    if (BView* field = FindControl(sen::onto::papers::attr::kCitationCount))
        SetTipOfAll(field, CitationsHelp().String());
}

// The publications of the work (the first list of the column of lists of a Reference): the files that are a version of it, read from the Publication relations of the file. The
// template has a text field named "publications" in its place, which is replaced by the list the first time. The list is for reading: a double click opens the file.
void ShojiWindow::RefreshPublications()
{
    if (fEntityView == NULL || fEntityView->GetView() == NULL)
        return;
    BView* view = fEntityView->GetView()->FindView("publications");
    if (view == NULL)
        return;
    ShojiListControl* list = dynamic_cast<ShojiListControl*>(view);
    if (list == NULL) {
        BTextControl* placeholder = dynamic_cast<BTextControl*>(view);
        BView* parent = placeholder != NULL ? placeholder->Parent() : NULL;
        BLayout* layout = parent != NULL ? parent->GetLayout() : NULL;
        const int32 index = layout != NULL ? layout->IndexOfView(placeholder) : -1;
        if (index < 0 || !layout->RemoveView(placeholder))
            return;
        list = new ShojiListControl("publications", ';');
        list->SetExternalTarget(BMessenger(this));
        layout->AddView(index, list);
        delete placeholder;
        list->SetFillsHeight(FormColumns::InListColumn(list));
        BString help(B_TRANSLATE("Local files for this work (preprint, accepted manuscript, version of record). Double-click to open."));
        shoji::SetFieldHelp(list, help.String());
        BString labelName("publications:label");
        shoji::SetFieldHelp(fEntityView->GetView()->FindView(labelName.String()), help.String());
        FormColumns::Balance(fEntityView->GetView());
    }

    font_height height;
    be_plain_font->GetHeight(&height);
    const float iconSize = std::max(16.0f, floorf(height.ascent + height.descent));
    std::vector<shoji::PublicationEntry> publications;
    shoji::ReadPublications(fRef, iconSize, &publications);
    std::vector<ShojiListControl::Entry> entries;
    for (shoji::PublicationEntry& publication : publications) {
        ShojiListControl::Entry entry;
        entry.text = publication.name;
        entry.icon = publication.icon;
        if (!publication.stage.IsEmpty())
            entry.tip = publication.stage;
        entry.data.AddString("id", publication.id);
        entry.data.AddRef("ref", &publication.file);
        entries.push_back(entry);
    }
    list->SetEntries(entries);
    if (fScroller != NULL)
        fScroller->Update();
}

// The file of the publication, in the application of its type (a PDF in the reader).
void ShojiWindow::OpenPublication(const BMessage& data)
{
    entry_ref ref;
    if (data.FindRef("ref", &ref) == B_OK)
        be_roster->Launch(&ref);
}

// The page of the account in the browser, or the Account file if it has none.
void ShojiWindow::OpenAccount(const BMessage& data)
{
    BString profile = data.GetString("profile", "");
    BUrl url(profile.String(), true);
    if (!profile.IsEmpty() && url.IsValid() && url.OpenWithPreferredApplication() == B_OK)
        return;
    entry_ref ref;
    if (data.FindRef("ref", &ref) != B_OK)
        return;
    BMessage open(B_REFS_RECEIVED);
    open.AddRef("refs", &ref);
    be_app_messenger.SendMessage(&open);
}

// The person does not hold the account any more: the relation goes (the list follows when the attribute changes), the Account file stays beside the person.
void ShojiWindow::RemoveAccount(const BMessage& data)
{
    if (!fWritable)
        return;
    status_t result = shoji::RemoveAccount(fRef, data.GetString("id", ""));
    if (result != B_OK)
        ShowUserError("Remove account", "Couldn't remove the account from this person.", result);
}

static BString TextOf(BView* view)
{
    BTextControl* field = dynamic_cast<BTextControl*>(view);
    return field != NULL ? BString(field->Text()) : BString();
}

// the form has the full name and the first and last name, as text fields that can be edited
bool ShojiWindow::HasNameFields()
{
    for (const char* name : { kFullName, kFirstName, kLastName }) {
        BTextControl* field = dynamic_cast<BTextControl*>(FindControl(name));
        const ShojiAttribute* attr = FindAttribute(name);
        if (field == NULL || attr == NULL || !attr->editable || !fWritable)
            return false;
    }
    return true;
}

void ShojiWindow::RememberNames()
{
    if (!HasNameFields())
        return;
    fNameLink.Remember(TextOf(FindControl(kFullName)).String(), TextOf(FindControl(kFirstName)).String(), TextOf(FindControl(kLastName)).String());
}

// a name field that follows another one: it shows the text, it is changed (not stored yet), and it is stored when the one that was typed is
void ShojiWindow::SetNameField(const char* name, const char* text)
{
    BTextControl* field = dynamic_cast<BTextControl*>(FindControl(name));
    if (field == NULL || strcmp(field->Text(), text) == 0)
        return;
    fNameSync = true;
    field->SetText(text);
    fNameSync = false;
    if (HasChanged(name)) {
        fDirty.insert(name);
        fAutoNamed.insert(name);
    } else {
        fDirty.erase(name);
        fAutoNamed.erase(name);
    }
    UpdateTitle();
    UpdateRevertButton();
}

void ShojiWindow::NameEdited(const char* name, bool entered)
{
    if (fNameSync || !HasNameFields())
        return;
    const bool full = strcmp(name, kFullName) == 0;
    if (!full && strcmp(name, kFirstName) != 0 && strcmp(name, kLastName) != 0)
        return;
    // (the parts follow the full name once it is entered; the full name follows the parts as they are typed, nothing is guessed there)
    if (full && !entered)
        return;
    const BString fullText = TextOf(FindControl(kFullName));
    const BString first = TextOf(FindControl(kFirstName));
    const BString last = TextOf(FindControl(kLastName));
    if (full) {
        BString newFirst, newLast;
        if (fNameLink.FullChanged(fullText.String(), &newFirst, &newLast)) {
            SetNameField(kFirstName, newFirst.String());
            SetNameField(kLastName, newLast.String());
        }
    } else {
        BString newFull;
        if (fNameLink.PartChanged(first.String(), last.String(), &newFull))
            SetNameField(kFullName, newFull.String());
    }
}

void ShojiWindow::PrefillNames()
{
    if (!HasNameFields())
        return;
    BString first, last;
    if (!shoji::NameLink::Prefill(TextOf(FindControl(kFullName)).String(), TextOf(FindControl(kFirstName)).String(), TextOf(FindControl(kLastName)).String(), &first, &last))
        return;
    SetNameField(kFirstName, first.String());
    SetNameField(kLastName, last.String());
    RememberNames();
}

void ShojiWindow::ShowTypeHelp()
{
    BView* field = FindControl("META:TYPE");
    if (field == NULL)
        return;
    BMimeType type(fMimeType.String());
    char description[B_MIME_TYPE_LENGTH];
    char name[B_MIME_TYPE_LENGTH];
    if (type.GetLongDescription(description) != B_OK || description[0] == '\0')
        return;
    BString help;
    if (type.GetShortDescription(name) == B_OK && name[0] != '\0')
        help << name << ": ";
    help << description;
    shoji::SetFieldHelp(field, help.String());
}

// An attribute was changed, by this window or by someone else. Our own writes find the file as we know it and are ignored.
// A field that is not being edited shows the new value; one with a change that is not stored yet asks what to do.
// The new value is also the one that Revert goes back to: it must not put back what others have replaced since.
void ShojiWindow::ExternalChange(const char* name)
{
    // the text of a time that is not exact is shown in the field of the time: a change of the one is a change of the other
    if (const char* time = sen::timeattr::PrimaryOf(name)) {
        ExternalChange(time);
        return;
    }
    const ShojiAttribute* attr = FindAttribute(name);
    BNode node(&fRef);
    if (attr == NULL || node.InitCheck() != B_OK)
        return;

    ShojiAttribute reread(*attr);
    BString text;
    status_t status = shoji::LoadAttribute(node, &reread, &text);
    if (status != B_OK && status != B_ENTRY_NOT_FOUND)
        return;
    bool present = status == B_OK;

    BString known;
    bool wasPresent = fValues.FindString(name, &known) == B_OK;
    if (present == wasPresent && text == known)
        return;

    BString mine;
    bool editing = fDirty.count(name) > 0 && shoji::GetControlValue(FindControl(name), &mine) && mine != text;
    if (!editing) {
        AdoptFileValue(name);
        return;
    }

    // the field is compared to the file as it is now, and Revert goes back to that
    fValues.RemoveName(name);
    if (present)
        fValues.AddString(name, text);
    if (fOriginal.count(name) > 0) {
        ShojiAttributeSnapshot snapshot;
        if (shoji::SnapshotAttribute(node, name, &snapshot) == B_OK)
            fOriginal[name] = snapshot;
    }
    UpdateRevertButton();

    if (fAsking.insert(name).second)
        AskAboutExternalChange(*attr, text.String(), mine.String());
}

// shows the value that the file has now, and takes it as the one to revert to
void ShojiWindow::AdoptFileValue(const char* name)
{
    const ShojiAttribute* attr = FindAttribute(name);
    BNode node(&fRef);
    if (attr == NULL || node.InitCheck() != B_OK)
        return;

    ShojiAttribute reread(*attr);
    BString text;
    status_t status = shoji::LoadAttribute(node, &reread, &text);
    if (status != B_OK && status != B_ENTRY_NOT_FOUND)
        return;

    fValues.RemoveName(name);
    if (status == B_OK)
        fValues.AddString(name, text);

    if (fOriginal.count(name) > 0) {
        ShojiAttributeSnapshot snapshot;
        if (shoji::SnapshotAttribute(node, name, &snapshot) == B_OK)
            fOriginal[name] = snapshot;
    }

    fDirty.erase(name);
    fAutoNamed.erase(name);
    shoji::SetControlValue(FindControl(name), text.String());
    // (a name that others changed is where the name fields start from)
    RememberNames();
    UpdateTitle();
    UpdateRevertButton();
}

// does not block the window; the answer comes back as a message
void ShojiWindow::AskAboutExternalChange(const ShojiAttribute& attr, const char* external, const char* mine)
{
    BString theirs(external), yours(mine);
    theirs.Truncate(60);
    yours.Truncate(60);

    BString msg(B_TRANSLATE("'%label%' was modified outside of Shoji while you were editing it.\n"
        "\n"
        "New value:  %theirs%\n"
        "Your value:  %yours%"));
    msg.ReplaceAll("%label%", attr.label.String());
    msg.ReplaceAll("%theirs%", theirs.IsEmpty() ? B_TRANSLATE("(removed)") : theirs.String());
    msg.ReplaceAll("%yours%", yours.IsEmpty() ? B_TRANSLATE("(empty)") : yours.String());

    BAlert* alert = new BAlert("Attribute modified externally", msg.String(), B_TRANSLATE("Keep my change"), B_TRANSLATE("Use new value"), NULL,
        B_WIDTH_AS_USUAL, B_WARNING_ALERT);
    alert->SetShortcut(0, B_ESCAPE);

    BMessage* choice = new BMessage(kMsgExternalChoice);
    choice->AddString(SHOJI_FIELD_ATTR, attr.name.String());
    alert->Go(new BInvoker(choice, this));
}

// is there anything to go back to: a change in the fields not stored yet, or an attribute that differs from the opened file
bool ShojiWindow::HasChangesSinceOpen()
{
    if (!fDirty.empty() || (fNoteText != NULL && (fNoteText->HasChangesSinceOpen() || fOpenedName != fRef.name)))
        return true;

    BNode node(&fRef);
    if (node.InitCheck() != B_OK)
        return false;

    for (const auto& original : fOriginal) {
        if (!shoji::SnapshotMatches(node, original.first.c_str(), original.second))
            return true;
    }
    return false;
}

void ShojiWindow::UpdateRevertButton()
{
    if (fRevertButton != NULL)
        fRevertButton->SetEnabled(HasChangesSinceOpen());
}

status_t ShojiWindow::CommitAll()
{
    // (a name that was typed for the place or the event of a context)
    if (fContext != NULL)
        fContext->Commit();
    status_t result = B_OK;
    std::set<std::string> dirty(fDirty);

    for (const std::string& name : dirty) {
        status_t status = Commit(name.c_str());
        if (status != B_OK)
            result = status;
    }
    const status_t text = SaveNoteText();
    if (text != B_OK)
        result = text;
    return result;
}

void ShojiWindow::UpdateTitle()
{
    BString title;
    if (!fDirty.empty() || (fNoteText != NULL && fNoteText->IsDirty()))
        title << "* ";
    title << fRef.name << " - Shoji";
    SetTitle(title.String());
}

// look up suitable view based on MIME type, fall back to generic form view if not available.
ShojiView* ShojiWindow::GetViewTemplateForType(const char* mimeType) {
    ShojiView* view = new ShojiTemplateView(mimeType);
    status_t status = view->Initialize();

    if (status == B_ENTRY_NOT_FOUND) {
        printf("no template found for type %s, falling back to generic form view.\n", mimeType);
        delete view;
        view = new ShojiGenericFormView();
        status = view->Initialize();
    }

    if (status != B_OK) {
        BString detail("Couldn't set up the view.");
        ShowUserError("Error", detail.String(), status);
        delete view;
        return NULL;
    }

    return view;
}

// The type that the file is for SEN: its semantic type (META:TYPE: a PDF that Paperboy found to be a scientific paper is that) if it is an installed type, else
// its MIME type (what its format is). The template and the attributes are those of that type.
status_t ShojiWindow::GetMimeTypeForRef(const entry_ref* ref, char* mimeType) {
    BNode sourceNode(ref);
    status_t result;
    if ((result = sourceNode.InitCheck()) != B_OK) {
        return result;
    }

    BString semantic;
    if (sourceNode.ReadAttrString("META:TYPE", &semantic) == B_OK && !semantic.IsEmpty()
            && semantic.Length() < B_MIME_TYPE_LENGTH && BMimeType(semantic.String()).IsInstalled()) {
        strlcpy(mimeType, semantic.String(), B_MIME_TYPE_LENGTH);
        return B_OK;
    }

    BNodeInfo sourceInfo(&sourceNode);
    if ((result = sourceInfo.InitCheck()) != B_OK) {
        return result;
    }
    if ((result = sourceInfo.GetType(mimeType)) != B_OK) {
        return result;
    }

    return B_OK;
}

void ShojiWindow::ShowUserError(const char *title, const char* message, status_t errorCode)
{
    BString msg(message);
    BString detail(B_TRANSLATE("Detail: %detail%"));
    detail.ReplaceAll("%detail%", strerror(errorCode));
    msg.Append("\n").Append(detail);

    BAlert* alert = new BAlert(
        title,
        msg.String(),
        B_TRANSLATE("Oh no."));

    alert->SetFlags(alert->Flags() | B_WARNING_ALERT | B_CLOSE_ON_ESCAPE);
    alert->Go();
}

// does not block the window, it may be shown while the window is left.
void ShojiWindow::ShowUserEditError(const ShojiAttribute& attr, status_t errorCode)
{
    BString msg(B_TRANSLATE("Couldn't save '%label%'.\n"));
    msg.ReplaceAll("%label%", attr.label.String());
    if (errorCode == B_BAD_VALUE)
        msg << B_TRANSLATE("That value isn't valid for this attribute. The previous value has been restored.");
    else {
        BString detail(B_TRANSLATE("Detail: %detail%"));
        detail.ReplaceAll("%detail%", strerror(errorCode));
        msg << detail;
    }

    BAlert* alert = new BAlert("Couldn't save value", msg.String(), B_TRANSLATE("Oh no."));
    alert->SetFlags(alert->Flags() | B_WARNING_ALERT | B_CLOSE_ON_ESCAPE);
    alert->Go(NULL);
}
