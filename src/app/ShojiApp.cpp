/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2024-2026 SEN Labs e.U.
 */

#include <Alert.h>
#include <AppFileInfo.h>
#include <Bitmap.h>
#include <FindDirectory.h>
#include <Roster.h>
#include <String.h>
#include <Directory.h>
#include <Entry.h>
#include <Errors.h>
#include <File.h>
#include <Path.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstring>

#include <sen/SenStripeDialog.h>
#include <sen/SenVersion.h>

#include "ShojiApp.h"
#include "ShojiSettingsWindow.h"
#include "ShojiWindow.h"
#include "ShojiTemplateView.h"
#include "../message/ShojiMessageWindow.h"

// custom template views
#include "../templates/application/x-person/ContactView.h"
#include "../templates/document/scientific-paper/PaperView.h"
#include "../templates/entity/x-vnd.sen-labs.entity.account/AccountView.h"
#include "../templates/entity/x-vnd.sen-labs.entity.book/BookView.h"
#include "../templates/entity/x-vnd.sen-labs.entity.institution/InstitutionView.h"
#include "../templates/entity/x-vnd.sen-labs.entity.reference/ReferenceView.h"
#include "../templates/entity/x-vnd.sen-labs.entity.person/PersonView.h"
#include "../templates/entity/x-vnd.sen-labs.entity.event/EventView.h"
#include "../templates/entity/x-vnd.sen-labs.entity.journal-entry/JournalView.h"
#include "../templates/entity/x-vnd.sen-labs.entity.place/PlaceView.h"
#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiApp"


const char* kApplicationSignature = "application/x-vnd.sen-labs.shoji";

// the permissions of the folders of the templates (rwxr-xr-x: it is a mode, not the flag of an open file, which B_READ_WRITE is)
static const mode_t kFolderMode = S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH;

namespace {

// the templates that Shoji brings: the MIME type, the view that is archived as its template, and how large the picture beside it is (1: the usual size)
struct TemplateSpec {
    const char* mimeType;
    BView*      (*create)();
    float       pictureScale;
};

// the picture of a paper is its first page: larger, so that the title can be made out
const float kPageScale = 1.75f;

BView* CreateContactView() { return new ContactView(); }
BView* CreateAccountView() { return new AccountView(); }
BView* CreateBookView() { return new BookView(); }
BView* CreateInstitutionView() { return new InstitutionView(); }
BView* CreateReferenceView() { return new ReferenceView(); }
BView* CreatePersonView() { return new PersonView(); }
BView* CreatePaperView() { return new PaperView(); }
BView* CreatePlaceView() { return new PlaceView(true); }
BView* CreateLocationView() { return new PlaceView(false); }
BView* CreateEventView() { return new EventView(); }
BView* CreateJournalView() { return new JournalView(); }

const TemplateSpec kTemplates[] = {
    { "application/x-person", CreateContactView, 1 },
    { "entity/x-vnd.sen-labs.entity.account", CreateAccountView, 1 },
    { "entity/x-vnd.sen-labs.entity.book", CreateBookView, 1 },
    { "entity/x-vnd.sen-labs.entity.institution", CreateInstitutionView, 1 },
    { "entity/x-vnd.sen-labs.entity.reference", CreateReferenceView, kPageScale },
    { "entity/x-vnd.sen-labs.entity.person", CreatePersonView, 1 },
    { "document/scientific-paper", CreatePaperView, kPageScale },
    { "entity/x-vnd.sen-labs.entity.place", CreatePlaceView, 1 },
    { "entity/x-vnd.sen-labs.entity.location", CreateLocationView, 1 },
    { "entity/x-vnd.sen-labs.entity.event", CreateEventView, 1 },
    { "entity/x-vnd.sen-labs.entity.journal-entry", CreateJournalView, 1 },
};

}   // namespace


ShojiApp::ShojiApp() : BApplication(kApplicationSignature),
    fOpenedFile(false),
    fWindowSeen(false),
    fStarted(system_time())
{
}

ShojiApp::~ShojiApp()
{
}

int main()
{
	ShojiApp* app = new ShojiApp();
    if (app->InitCheck() != B_OK) {
        delete app;
        return 1;
    }
	app->Run();

	delete app;
	return 0;
}

// Shoji is a multiple launch application that is not a background application: each file that is opened from a Tracker window may start an instance, and
// the instance ends with its last window (a BApplication does not do that by itself). The windows are looked at twice a second, which also covers the
// About window; a program that was started without a file and has no window to show does not stay either.
void ShojiApp::ReadyToRun()
{
    SetPulseRate(500000);

    // started with no file (from the Deskbar menu): there is nothing to edit, the settings are what there is to see
    if (!fOpenedFile && CountWindows() == 0)
        ShowSettings();
}

// The settings window, one of it: a second request brings the first to the front.
void ShojiApp::ShowSettings()
{
    for (int32 i = 0; i < CountWindows(); i++) {
        ShojiSettingsWindow* window = dynamic_cast<ShojiSettingsWindow*>(WindowAt(i));
        if (window != NULL) {
            window->Activate();
            return;
        }
    }
    (new ShojiSettingsWindow())->Show();
}

void ShojiApp::MessageReceived(BMessage* message)
{
    switch (message->what) {
        case kMsgShowSettings:
            ShowSettings();
            break;
        default:
            BApplication::MessageReceived(message);
    }
}

void ShojiApp::Pulse()
{
    if (CountWindows() > 0) {
        fWindowSeen = true;
        return;
    }
    if (fWindowSeen || system_time() - fStarted > 3000000)
        PostMessage(B_QUIT_REQUESTED);
}

// The logo of Shoji for the stripe of the About window: what the package brings (data/shoji/logo.jpg of the data folders), else, for a program that runs
// from its source tree, the picture of the repository.
static BBitmap* LoadLogo(float height)
{
    const directory_which folders[] = {B_USER_DATA_DIRECTORY, B_USER_NONPACKAGED_DATA_DIRECTORY, B_SYSTEM_DATA_DIRECTORY, B_SYSTEM_NONPACKAGED_DATA_DIRECTORY};
    for (directory_which folder : folders) {
        BPath path;
        if (find_directory(folder, &path) != B_OK || path.Append("shoji/logo.jpg") != B_OK)
            continue;
        BBitmap* logo = sen::LoadDialogImage(path.Path(), height);
        if (logo != NULL)
            return logo;
    }
    app_info info;
    BPath path;
    if (be_app->GetAppInfo(&info) == B_OK && path.SetTo(&info.ref) == B_OK && path.GetParent(&path) == B_OK && path.GetParent(&path) == B_OK
            && path.Append("images/shoji-logo.jpg") == B_OK)
        return sen::LoadDialogImage(path.Path(), height);
    return NULL;
}

// The About window of SEN (sento, SenStripeDialog.h): the name, the version and the description of the version resource, and the logo on the stripe.
void ShojiApp::AboutRequested()
{
    app_info info;
    if (GetAppInfo(&info) != B_OK)
        return;

    version_info version;
    memset(&version, 0, sizeof(version));
    BFile file(&info.ref, B_READ_ONLY);
    BAppFileInfo appInfo(&file);
    bool hasVersion = file.InitCheck() == B_OK && appInfo.GetVersionInfo(&version, B_APP_VERSION_KIND) == B_OK;

    BString name(hasVersion && version.short_info[0] != '\0' ? version.short_info : info.ref.name);
    BString number;
    if (hasVersion)
        number = sen::VersionText(version, info.ref);	// 1.0.0-beta.7-9: the package revision is added
    BString copyright("Copyright " B_UTF8_COPYRIGHT " 2024-2026 SEN Labs e.U.\nPart of SEN, the Semantic Extensions\nNative for Haiku (MIT license).");

    sen::AboutDialog* window = new sen::AboutDialog(name.String(), number.String(), hasVersion ? version.long_info : "", copyright.String(),
        LoadLogo(128));
    window->ShowCentered();
}

void ShojiApp::ArgvReceived(int32 argc, char **argv)
{
    if (argc < 2) {
        // todo: show empty splash screen and allow drag&drop
        return;
    }

    if (strcmp(argv[1], "-g") == 0 || strcmp(argv[1], "--generate") == 0) {
        printf("generating templates...\n");
        status_t status = GenerateTemplates();

        if (status == B_OK) {
            printf("templates generated successfully.\n");
        } else {
            printf("error generating templates: %s\n", strerror(status));
        }
        Quit();
        return;
    }

    // the files to open: all arguments
    BMessage refsMsg(B_REFS_RECEIVED);
    for (int32 i = 1; i < argc; i++) {
        BEntry entry(argv[i]);
        entry_ref ref;
        status_t status = entry.InitCheck();
        if (status == B_OK)
            status = entry.GetRef(&ref);
        if (status != B_OK) {
            fprintf(stderr, "cannot open %s: %s\n", argv[i], strerror(status));
            continue;
        }
        refsMsg.AddRef("refs", &ref);
    }

    RefsReceived(&refsMsg);
}

void ShojiApp::RefsReceived(BMessage *message)
{
    entry_ref ref;
    int32 opened = 0;

    for (int32 i = 0; message->FindRef("refs", i, &ref) == B_OK; i++) {
        fOpenedFile = true;
        // a file that is a flattened message (a settings file) is a form of its fields, any other has attributes
        BMessage data;
        BWindow* window;
        if (ShojiMessageWindow::LoadMessageFile(ref, &data))
            window = new ShojiMessageWindow(ref, data);
        else
            window = new ShojiWindow(&ref);
        window->Show();
        opened++;
    }

    if (opened == 0) {
        BAlert* alert = new BAlert("Error launching Shoji",
            B_TRANSLATE("Failed to resolve input file."),
            B_TRANSLATE("Oh no."));
        alert->SetFlags(alert->Flags() | B_WARNING_ALERT | B_CLOSE_ON_ESCAPE);
        alert->Go();

        // nothing to show: do not stay around without a window
        if (CountWindows() == 0)
            Quit();
    }
}

// archives the template views to ./generated/<MIME type>/template.view
status_t ShojiApp::GenerateTemplates() {
    BPath outPath("./generated");
    status_t result = create_directory(outPath.Path(), kFolderMode);
    if (result != B_OK && result != B_FILE_EXISTS) {
        return result;
    }

    for (const TemplateSpec& spec : kTemplates) {
        BPath viewPath(outPath);
        viewPath.Append(spec.mimeType);

        printf("generating template %s...\n", viewPath.Path());
        result = create_directory(viewPath.Path(), kFolderMode);
        if (result != B_OK && result != B_FILE_EXISTS)
            return result;

        BView* view = spec.create();
        BMessage flat;
        result = view->Archive(&flat);
        delete view;
        if (result == B_OK && spec.pictureScale != 1)
            result = flat.AddFloat(SHOJI_FIELD_PICTURE_SCALE, spec.pictureScale);
        if (result != B_OK)
            return result;

        viewPath.Append("template.view");
        BFile outFile(viewPath.Path(), B_CREATE_FILE | B_ERASE_FILE | B_READ_WRITE);
        result = outFile.InitCheck();
        if (result == B_OK)
            result = flat.Flatten(&outFile);
        if (result != B_OK)
            return result;
    }

    return B_OK;
}
