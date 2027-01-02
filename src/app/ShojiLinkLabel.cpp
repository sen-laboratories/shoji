/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiLinkLabel.h"

#include "ShojiAbstract.h"

#include <Alert.h>
#include <Application.h>
#include <Cursor.h>
#include <Font.h>
#include <LayoutUtils.h>
#include <Messenger.h>
#include <MimeType.h>
#include <Node.h>
#include <NodeInfo.h>
#include <Path.h>
#include <Query.h>
#include <Roster.h>
#include <Volume.h>
#include <TextControl.h>
#include <Url.h>
#include <Window.h>
#include <fs_attr.h>

#include <sen/Sen.h>
#include <sen/SenAttributes.h>
#include <sen/SenMessages.h>
#include <sen/SenContexts.h>
#include <sen/SenLibrary.h>
#include <sen/SenOntoPapers.h>
#include <sen/SenOntoPeople.h>
#include <sen/SenOntoSpatial.h>
#include <sen/SenTrash.h>

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiLinkLabel"


static const char* const kFileTypesSignature = "application/x-vnd.Haiku-FileTypes";
static const char* const kPlaceEnricherSignature = "application/x-vnd.sen-plugin.sen-labs.place-enricher";


namespace shoji {

/**
 * The place that the file was linked to for this text: the relation *Located near* with the text as its label (the place enricher made it when the link was followed first). Asked of the SEN
 * server for the file that the target is. Returns false if there is none (the text was not followed yet, or changed since).
 */
static bool
FindLinkedPlace(const entry_ref& file, const BString& text, entry_ref* place)
{
    BString type(sen::onto::spatial::mime::kLocatedNear);
    type.RemoveFirst("relation/");
    BString attribute(sen::attr::kRelationPrefix);
    attribute << type;

    BNode node(&file);
    attr_info info;
    if (node.InitCheck() != B_OK || node.GetAttrInfo(attribute.String(), &info) != B_OK || info.size <= 0)
        return false;
    char* buffer = new char[info.size];
    BMessage relations;
    const bool read = node.ReadAttr(attribute.String(), info.type, 0, buffer, info.size) == info.size && relations.Unflatten(buffer) == B_OK;
    delete[] buffer;
    if (!read)
        return false;

    // (the targets are the names of the fields, a message of properties each; several relations to the same target are several messages of the field)
    char* targetId;
    type_code fieldType;
    int32 count;
    for (int32 i = 0; relations.GetInfo(B_MESSAGE_TYPE, i, &targetId, &fieldType, &count) == B_OK; i++) {
        for (int32 j = 0; j < count; j++) {
            BMessage properties;
            if (relations.FindMessage(targetId, j, &properties) != B_OK)
                continue;
            BString label(properties.GetString(sen::attr::kRelationLabel, ""));
            label.Trim();
            if (label.IsEmpty() || label.ICompare(text) != 0)
                continue;
            BMessage ask(sen::cmd::kQueryRefForId), reply;
            ask.AddString(sen::attr::kId, targetId);
            if (BMessenger(sen::kServerSignature).SendMessage(&ask, &reply, 5000000, 5000000) == B_OK && reply.FindRef("ref", place) == B_OK && BEntry(place).Exists())
                return true;
        }
    }
    return false;
}


LinkKind
LinkKindOf(const char* attribute, const char* mimeType)
{
    if (strcmp(attribute, "foaf:homepage") == 0 || strcmp(attribute, "foaf:accountServiceHomepage") == 0 || strcmp(attribute, "foaf:accountProfilePage") == 0 || strcmp(attribute, "schema:url") == 0 || strcmp(attribute, "schema:contentUrl") == 0 || strcmp(attribute, "SEN:meetingUrl") == 0)
        return kWebLink;
    if (strcmp(attribute, "foaf:mbox") == 0)
        return kMailLink;
    if (strcmp(attribute, "schema:homeLocation") == 0 || strcmp(attribute, "schema:location") == 0)
        return kPlaceLink;
    // the city of a person, an institution or anything else that is somewhere is a place of its own; the city of a place is the data of that place
    if (strcmp(attribute, "schema:addressLocality") == 0 && (mimeType == NULL || (strcmp(mimeType, "entity/x-vnd.sen-labs.entity.place") != 0
            && strcmp(mimeType, "entity/x-vnd.sen-labs.entity.location") != 0)))
        return kPlaceLink;
    if (strcmp(attribute, sen::attr::kType) == 0)
        return kTypeLink;
    if (strcmp(attribute, sen::onto::people::attr::kOrcid) == 0)
        return kOrcidLink;
    if (strcmp(attribute, sen::onto::people::attr::kWorksFor) == 0)
        return kOrganizationLink;
    if (strcmp(attribute, kAbstractField) == 0)
        return kAbstractLink;
    // (a work and its papers have citation relations; an institution has a count of citations too, but none)
    if (strcmp(attribute, sen::onto::papers::attr::kCitationCount) == 0 && (mimeType == NULL || strcmp(mimeType, sen::onto::papers::mime::kReference) == 0
            || strcmp(mimeType, sen::onto::papers::mime::kScientificPaper) == 0))
        return kCitationsLink;
    return kNoLink;
}


static BString
CitationsAttribute()
{
    BString attribute(sen::onto::papers::mime::kCitation);
    attribute.RemoveFirst("relation/");
    attribute.Prepend(sen::attr::kRelationPrefix);
    return attribute;
}


bool
IsCitationsAttribute(const char* attribute)
{
    return attribute != NULL && CitationsAttribute() == attribute;
}


bool
CanResolveCitations(const entry_ref& file)
{
    BString attribute(sen::onto::papers::mime::kPublication);
    attribute.RemoveFirst("relation/");
    attribute.Prepend(sen::attr::kRelationPrefix);
    attr_info info;
    BNode node(&file);
    return node.InitCheck() == B_OK && node.GetAttrInfo(attribute.String(), &info) == B_OK && info.size > 0;
}


int32
CountCitations(const entry_ref& file, int32* citedBy, int32* listedOnly)
{
    if (citedBy != NULL)
        *citedBy = 0;
    if (listedOnly != NULL)
        *listedOnly = 0;
    const BString attribute = CitationsAttribute();
    BNode node(&file);
    attr_info info;
    if (node.InitCheck() != B_OK || node.GetAttrInfo(attribute.String(), &info) != B_OK || info.size <= 0)
        return 0;
    std::vector<char> buffer(info.size);
    BMessage relations;
    if (node.ReadAttr(attribute.String(), info.type, 0, buffer.data(), info.size) != info.size || relations.Unflatten(buffer.data()) != B_OK)
        return 0;
    // (one field for each related file, named after its id, with the sets of its relations; the other direction is labelled "cited by")
    const int32 count = relations.CountNames(B_MESSAGE_TYPE);
    char* name = NULL;
    type_code type = 0;
    int32 sets = 0;
    for (int32 i = 0; (citedBy != NULL || listedOnly != NULL) && relations.GetInfo(B_MESSAGE_TYPE, i, &name, &type, &sets) == B_OK; i++) {
        BMessage set;
        for (int32 k = 0; k < sets && relations.FindMessage(name, k, &set) == B_OK; k++) {
            if (listedOnly != NULL && set.GetBool(sen::key::kPending, false)) {
                (*listedOnly)++;
                break;
            }
            if (citedBy != NULL && strcmp(set.GetString(sen::attr::kRelationLabel, ""), "cited by") == 0) {
                (*citedBy)++;
                break;
            }
        }
    }
    return count;
}


// The ORCID iD in a text: the bare iD (0000-0002-1825-0097) or the address of its page (https://orcid.org/0000-0002-1825-0097); four groups of four digits, the last character may be X
// (its check digit). False if the text is no ORCID iD.
static bool
OrcidOf(BString text, BString* orcid)
{
    text.Trim();
    const int32 host = text.IFindFirst("orcid.org/");
    if (host >= 0)
        text.Remove(0, host + 10);
    text.RemoveAll("/");
    text.ToUpper();
    if (text.Length() != 19)
        return false;
    for (int32 i = 0; i < 19; i++) {
        const char c = text[i];
        const bool dash = i == 4 || i == 9 || i == 14;
        if (dash ? c != '-' : !(isdigit((unsigned char)c) || (i == 18 && c == 'X')))
            return false;
    }
    *orcid = text;
    return true;
}


// a text as the value of a query: the characters that the query language reads otherwise are escaped (a name with a quote or a wildcard in it is matched as it is written)
static BString
QueryValue(const char* text)
{
    BString value;
    for (const char* c = text; *c != '\0'; c++) {
        if (strchr("\"\\*?[]'", *c) != NULL)
            value << '\\';
        value << *c;
    }
    return value;
}


// The Library that a path is in: the deepest Library of a context that holds it (the Library of a context may be inside the default one, ~/Library/<context>), "" if none does.
static BString
LibraryOfPath(const char* path)
{
    std::vector<std::string> contexts;
    std::string current;
    sen::contexts::List(&contexts, &current);
    BString deepest;
    for (const std::string& context : contexts) {
        BString library;
        if (sen::library::PathFor(NULL, &library, context.c_str(), false) != B_OK || library.IsEmpty())
            continue;
        BString prefix(library);
        if (!prefix.EndsWith("/"))
            prefix << "/";
        if (strncmp(path, prefix.String(), prefix.Length()) == 0 && library.Length() > deepest.Length())
            deepest = library;
    }
    return deepest;
}


bool
FindOrganization(const entry_ref& file, const char* name, entry_ref* organization)
{
    BString text(name);
    text.Trim();
    BPath filePath(&file);
    if (text.IsEmpty() || filePath.InitCheck() != B_OK)
        return false;
    const BString library = LibraryOfPath(filePath.Path());
    BPath fileFolder;
    filePath.GetParent(&fileFolder);

    // (the types first: BEOS:TYPE is indexed, the name of an organization is not)
    const BString value = QueryValue(text.String());
    BString predicate;
    predicate << "(((BEOS:TYPE==\"" << sen::onto::people::mime::kOrganization << "\")||(BEOS:TYPE==\"" << sen::onto::people::mime::kInstitution << "\"))"
        << "&&((foaf:name==\"" << value << "\")||(name==\"" << value << "\")))";
    BVolume volume(file.device);
    BQuery query;
    if (query.SetVolume(&volume) != B_OK || query.SetPredicate(predicate.String()) != B_OK || query.Fetch() != B_OK)
        return false;
    entry_ref found;
    while (query.GetNextRef(&found) == B_OK) {
        BPath path(&found);
        if (path.InitCheck() != B_OK || sen::trash::IsInTrash(found))
            continue;
        BPath folder;
        path.GetParent(&folder);
        // the same Library; outside of all Libraries, the same folder
        if (library.IsEmpty() ? folder == fileFolder : LibraryOfPath(path.Path()) == library) {
            *organization = found;
            return true;
        }
    }
    return false;
}


// a text as a part of an address: every byte that is not a letter, a digit or one of -._~ as %XX. Not BUrl::UrlEncode(), which writes %FFFF for the bytes of letters outside ASCII
// (see sento/docs/haiku-issues.md)
static BString
EncodeForAddress(const BString& text)
{
    BString encoded;
    for (int32 i = 0; i < text.Length(); i++) {
        const unsigned char c = text[i];
        if (c < 0x80 && (isalnum(c) || strchr("-._~", c) != NULL)) {
            encoded << (char)c;
        } else {
            char hex[4];
            snprintf(hex, sizeof(hex), "%%%02X", c);
            encoded << hex;
        }
    }
    return encoded;
}


status_t
SearchForSource(const char* title, const entry_ref& file)
{
    BString words(title);
    words.Trim();
    if (words.IsEmpty())
        words = file.name;
    words.ReplaceAll("\"", "");
    BString query;
    query << "\"" << words << "\"";

    // (the first of the authors, "J. Pachocki, A. N. Other": the last word of the name)
    BString authors;
    BNode node(&file);
    if (node.ReadAttrString("dc:creator", &authors) == B_OK) {
        const int32 comma = authors.FindFirst(',');
        if (comma >= 0)
            authors.Truncate(comma);
        authors.Trim();
        const int32 space = authors.FindLast(' ');
        if (space >= 0)
            authors.Remove(0, space + 1);
        if (!authors.IsEmpty())
            query << " " << authors;
    }

    BString address("https://duckduckgo.com/?q=");
    address << EncodeForAddress(query);
    BUrl url(address, true);
    return url.OpenWithPreferredApplication();
}


bool
OpenLinkedPlace(const entry_ref& file, const char* text)
{
    BString value(text);
    value.Trim();
    entry_ref linked;
    if (value.IsEmpty() || !FindLinkedPlace(file, value, &linked))
        return false;
    BMessage open(B_REFS_RECEIVED);
    open.AddRef("refs", &linked);
    return be_app_messenger.SendMessage(&open) == B_OK;
}


bool
IsRelationAttribute(const char* attribute)
{
    return strncmp(attribute, sen::attr::kRelationPrefix, strlen(sen::attr::kRelationPrefix)) == 0;
}


status_t
OpenLink(LinkKind kind, const char* text, const entry_ref& file, bool* lookupStarted)
{
    if (lookupStarted != NULL)
        *lookupStarted = false;
    if (kind == kCitationsLink) {
        // the file manager (Akita) makes the folder of the relations; no answer is waited for, it can take a while (works that are cited become files then)
        BMessenger tracker("application/x-vnd.Be-TRAK");
        if (!tracker.IsValid())
            return B_NOT_INITIALIZED;
        BMessage open(sen::cmd::kOpenRelationsOfType);
        open.AddRef(sen::key::kSourceRef, &file);
        open.AddString(sen::key::kRelationType, sen::onto::papers::mime::kCitation);
        return tracker.SendMessage(&open);
    }

    BString value(text);
    value.Trim();
    if (value.IsEmpty())
        return B_BAD_VALUE;

    if (kind == kWebLink) {
        // (an address without a scheme, as people write it: www.sen-labs.org)
        if (value.FindFirst("://") < 0)
            value.Prepend("https://");
        BUrl url(value, true);
        if (!url.IsValid()) {
            (new BAlert("link", B_TRANSLATE("This doesn't look like a web address a browser can open."), B_TRANSLATE("OK"), NULL, NULL, B_WIDTH_AS_USUAL, B_WARNING_ALERT))->Go(NULL);
            return B_BAD_VALUE;
        }
        return url.OpenWithPreferredApplication();
    }

    if (kind == kMailLink) {
        // (the address as it is stored: `mailto:` in front of it or not, and a name in front of it as in "Ann <ann@example.org>")
        const int32 open = value.FindFirst('<');
        const int32 close = value.FindLast('>');
        if (open >= 0 && close > open)
            value.Truncate(close).Remove(0, open + 1);
        if (value.IFindFirst("mailto:") == 0)
            value.Remove(0, 7);
        value.Trim();
        if (value.FindFirst('@') <= 0) {
            (new BAlert("link", B_TRANSLATE("This doesn't look like a valid email address."), B_TRANSLATE("OK"), NULL, NULL, B_WIDTH_AS_USUAL, B_WARNING_ALERT))->Go(NULL);
            return B_BAD_VALUE;
        }
        value.Prepend("mailto:");
        BUrl url(value, true);
        return url.OpenWithPreferredApplication();
    }

    if (kind == kOrcidLink) {
        BString orcid;
        if (!OrcidOf(value, &orcid)) {
            (new BAlert("link", B_TRANSLATE("This doesn't look like an ORCID iD (expected four groups of four digits, e.g., 0000-0002-1825-0097)."), B_TRANSLATE("OK"), NULL, NULL, B_WIDTH_AS_USUAL,
                B_WARNING_ALERT))->Go(NULL);
            return B_BAD_VALUE;
        }
        BString address("https://orcid.org/");
        address << orcid;
        BUrl url(address, true);
        return url.OpenWithPreferredApplication();
    }

    if (kind == kOrganizationLink) {
        entry_ref organization;
        if (!FindOrganization(file, value.String(), &organization))
            return B_ENTRY_NOT_FOUND;
        BMessage open(B_REFS_RECEIVED);
        open.AddRef("refs", &organization);
        return be_app_messenger.SendMessage(&open);
    }

    if (kind == kAbstractLink) {
        entry_ref abstract;
        if (!FindAbstract(file, &abstract))
            return B_ENTRY_NOT_FOUND;
        const status_t result = be_roster->Launch(&abstract);
        return result == B_ALREADY_RUNNING ? B_OK : result;
    }

    if (kind == kTypeLink) {
        // the SEN server shows the type in FileTypes: the one of SEN if it is installed and wanted (a setting), else the one of Haiku (-type). One place decides, as for the other links to types.
        BMessenger server(sen::kServerSignature);
        if (server.IsValid()) {
            BMessage open(sen::cmd::kUiOpenType);
            open.AddString(sen::key::kType, value.String());
            return server.SendMessage(&open);
        }
        // (no server: the FileTypes of Haiku shows the type when it starts: FileTypes -type <MIME type>; one that runs already is only brought to the front, see docs/haiku-issues.md)
        const char* arguments[] = { "-type", value.String() };
        status_t result = be_roster->Launch(kFileTypesSignature, 2, arguments);
        if (result == B_ALREADY_RUNNING)
            result = B_OK;
        if (result != B_OK)
            (new BAlert("link", B_TRANSLATE("Couldn't open FileTypes preferences."), B_TRANSLATE("OK"), NULL, NULL, B_WIDTH_AS_USUAL, B_WARNING_ALERT))->Go(NULL);
        return result;
    }

    if (kind == kPlaceLink) {
        // the place was looked up for this text before: it is opened (in a window of its own), not looked up again
        if (OpenLinkedPlace(file, value))
            return B_OK;
        // the enricher of places is asked for the place of that name (it chooses if there are several, as it does for any file), makes it a file of its own and relates this one to it
        entry_ref plugin;
        if (be_roster->FindApp(kPlaceEnricherSignature, &plugin) != B_OK) {
            (new BAlert("link", B_TRANSLATE("The place enricher (SEN Spaces) isn't installed. Install the sen_plugin_place_enricher package to look up places."), B_TRANSLATE("OK"), NULL, NULL,
                B_WIDTH_AS_USUAL, B_WARNING_ALERT))->Go(NULL);
            return B_NAME_NOT_FOUND;
        }
        BMessage lookup(B_REFS_RECEIVED);
        lookup.AddRef("refs", &file);
        lookup.AddString("query", value.String());
        lookup.AddBool("wipe", false);
        status_t result = be_roster->Launch(&plugin, &lookup);
        if (result == B_ALREADY_RUNNING)
            result = B_OK;
        if (result == B_OK && lookupStarted != NULL)
            *lookupStarted = true;
        return result;
    }
    return B_BAD_VALUE;
}

}   // namespace shoji


ShojiLinkLabel::ShojiLinkLabel(const char* attribute, const char* text, bool rightAligned)
    :
    BView(NULL, B_WILL_DRAW | B_PULSE_NEEDED | B_FULL_UPDATE_ON_RESIZE),
    fAttribute(attribute),
    fText(text),
    fHover(false),
    fWasActive(false),
    fRightAligned(rightAligned),
    fKind(shoji::LinkKindOf(attribute)),
    fCheckedFound(false),
    fSearchable(false),
    fSearched(false)
{
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    SetExplicitAlignment(BAlignment(rightAligned ? B_ALIGN_RIGHT : B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
}


// what the label of an empty source says
static const char*
SearchText()
{
    return B_TRANSLATE("Find source");
}


void
ShojiLinkLabel::AttachedToWindow()
{
    BView::AttachedToWindow();
    fWasActive = _Active();
    fSearched = false;
}


void
ShojiLinkLabel::SetFile(const entry_ref& file)
{
    fFile = file;
    fCheckedText = "";
    fCheckedFound = false;

    char type[B_MIME_TYPE_LENGTH] = "";
    BNode node(&file);
    fSearchable = fAttribute == "schema:url" && node.InitCheck() == B_OK && BNodeInfo(&node).GetType(type) == B_OK
        && strcmp(type, sen::onto::papers::mime::kReference) == 0;
    if (fSearchable) {
        InvalidateLayout();
        Invalidate();
    }
}


void
ShojiLinkLabel::SetFollowable(bool followable)
{
    fFollowable = followable ? 1 : 0;
    Invalidate();
}


bool
ShojiLinkLabel::_Searches()
{
    if (!fSearchable || Window() == NULL)
        return false;
    BTextControl* field = dynamic_cast<BTextControl*>(Window()->FindView(fAttribute.String()));
    if (field == NULL)
        return false;
    BString text(field->Text());
    text.Trim();
    return text.IsEmpty();
}


bool
ShojiLinkLabel::_Active()
{
    if (fFollowable >= 0)
        return fFollowable == 1;
    if (Window() == NULL)
        return false;
    // (what the file has, whatever the number says: a work without a count can be cited by files here)
    if (fKind == shoji::kCitationsLink)
        return fFile.name != NULL && (shoji::CountCitations(fFile) > 0 || shoji::CanResolveCitations(fFile));
    BTextControl* field = dynamic_cast<BTextControl*>(Window()->FindView(fAttribute.String()));
    if (field == NULL)
        return false;
    BString text(field->Text());
    text.Trim();
    if ((fKind != shoji::kOrganizationLink && fKind != shoji::kAbstractLink) || text.IsEmpty())
        return !text.IsEmpty();
    // (a link only if there is the file to open: looked for once per text)
    if (text != fCheckedText) {
        fCheckedText = text;
        entry_ref found;
        fCheckedFound = fFile.name != NULL && (fKind == shoji::kAbstractLink ? shoji::FindAbstract(fFile, &found)
            : shoji::FindOrganization(fFile, text.String(), &found));
    }
    return fCheckedFound;
}


void
ShojiLinkLabel::Draw(BRect)
{
    const bool searches = _Searches();
    const bool active = searches || _Active();
    const char* text = searches ? SearchText() : fText.String();
    BFont font;
    GetFont(&font);
    font.SetFace(active ? B_UNDERSCORE_FACE : B_REGULAR_FACE);
    SetFont(&font);
    // (the colour is looked up here: SetHighUIColor() lets the app_server look it up, and the app_server has no default for a link colour that the appearance settings
    // never stored, only ui_color() has; the link was drawn black then, except right after the mouse moved over it)
    SetHighColor(ui_color(active ? (fHover ? B_LINK_HOVER_COLOR : B_LINK_TEXT_COLOR) : B_PANEL_TEXT_COLOR));

    font_height height;
    font.GetHeight(&height);
    const float width = font.StringWidth(text);
    DrawString(text, BPoint(fRightAligned ? Bounds().right - width : 0,
        floorf((Bounds().Height() - (height.ascent + height.descent)) / 2 + height.ascent)));
}


void
ShojiLinkLabel::MouseMoved(BPoint where, uint32 transit, const BMessage* dragMessage)
{
    const bool active = _Searches() || _Active();
    const bool inside = transit != B_EXITED_VIEW && transit != B_OUTSIDE_VIEW;
    // the cursor of a link while there is something to follow, else the one of the system
    BCursor cursor(inside && active ? B_CURSOR_ID_FOLLOW_LINK : B_CURSOR_ID_SYSTEM_DEFAULT);
    SetViewCursor(&cursor);
    if (inside != fHover) {
        fHover = inside;
        Invalidate();
    }
    BView::MouseMoved(where, transit, dragMessage);
}


void
ShojiLinkLabel::MouseDown(BPoint where)
{
    BMessage* current = Window() != NULL ? Window()->CurrentMessage() : NULL;
    int32 buttons = 0;
    if (current != NULL)
        current->FindInt32("buttons", &buttons);
    const bool searches = _Searches();
    if ((searches || _Active()) && (buttons & B_PRIMARY_MOUSE_BUTTON) != 0) {
        BMessage clicked(kClicked);
        clicked.AddString("attribute", fAttribute.String());
        clicked.AddBool("search", searches);
        Window()->PostMessage(&clicked);
        return;
    }
    BView::MouseDown(where);
}


void
ShojiLinkLabel::Pulse()
{
    // the field was edited: the label is a link now (or no longer)
    const bool active = _Active();
    const bool searches = _Searches();
    if (active != fWasActive || searches != fSearched) {
        fWasActive = active;
        fSearched = searches;
        SetToolTip(searches ? B_TRANSLATE("Searches the web for this title and author. Paste the page URL here, then enrich.") : NULL);
        Invalidate();
    }
}


BSize
ShojiLinkLabel::MinSize()
{
    return PreferredSize();
}


BSize
ShojiLinkLabel::MaxSize()
{
    return BLayoutUtils::ComposeSize(ExplicitMaxSize(), BSize(B_SIZE_UNLIMITED, B_SIZE_UNLIMITED));
}


BSize
ShojiLinkLabel::PreferredSize()
{
    BFont font;
    GetFont(&font);
    font_height height;
    font.GetHeight(&height);
    float width = font.StringWidth(fText.String());
    if (fSearchable)    // (room for both texts: the form does not move when the field is filled)
        width = max_c(width, font.StringWidth(SearchText()));
    return BSize(ceilf(width) + 1, ceilf(height.ascent + height.descent + height.leading));
}
