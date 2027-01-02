/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Entry.h>
#include <String.h>
#include <View.h>

namespace shoji {

/** What the label of a field does when it is clicked. */
enum LinkKind {
    kNoLink,
    kWebLink,       ///< the text is an address: it opens in the web browser of the user
    kMailLink,      ///< the text is an e-mail address: a new message to it is started in the mail program of the user
    kPlaceLink,     ///< the text is the name of a place: the enricher of places looks it up (once), makes the place and relates the file to it; the place opens in a window of Shoji
    kTypeLink,      ///< the text is a MIME type (the semantic type, META:TYPE): it is shown in the FileTypes preferences
    kOrcidLink,     ///< the text is an ORCID iD (0000-0002-1825-0097, or its address): the page of the researcher at orcid.org opens in the web browser
    kOrganizationLink,  ///< the text is the name of an organization (the company of a person): its entity (an Organization or an Institution) in the same Library as the file opens in a
                        ///< window of Shoji; a link only while there is one
    kAbstractLink,      ///< the text is the abstract of a work: the file that holds it (shoji::FindAbstract) opens in its application; a link only while there is one
    kCitationsLink      ///< the number of citations of a Reference: its citation relations open as a relation folder in the file manager; a link while the file has or can get some
};

/**
 * The attributes that have a link label (a later version can read this from the ontology): the same ones in every form, so that a homepage, an e-mail address, a place and a type are
 * followed in the same way wherever they stand. @p mimeType is the type that the form is for, if it is known: the city of a place is the place itself and no link to one.
 */
LinkKind LinkKindOf(const char* attribute, const char* mimeType = NULL);

/** whether the citations of the file can still be worked out: it is a publication of a work or has publications (Paperboy does it when they are first opened) */
bool CanResolveCitations(const entry_ref& file);

/** how many works the file has citation relations with (cited by it, or citing it); @p citedBy (if not NULL) gets how many of those cite it, @p listedOnly how many are no files
  * here yet (works of the reference list that are only known by what the list says) */
int32 CountCitations(const entry_ref& file, int32* citedBy = NULL, int32* listedOnly = NULL);
/** whether a change of this attribute changes them */
bool IsCitationsAttribute(const char* attribute);

/**
 * What a click on the label of @p attribute does for the text of its field; @p file is the file that the form shows. For a place that was looked up before, the place is opened; if it has to be
 * looked up (the enricher of places works on its own), @p lookupStarted is set and the caller opens the place when the relation to it appears (OpenLinkedPlace).
 */
status_t OpenLink(LinkKind kind, const char* text, const entry_ref& file, bool* lookupStarted = NULL);

/**
 * Searches the web for the page of a work whose source is not known: the @p title and the family name of the first author in @p file, in the web browser of the user. Nothing is read back:
 * the user enters the address of the page as the source, from which the enricher of papers reads.
 */
status_t SearchForSource(const char* title, const entry_ref& file);

/** Opens the place that @p file was linked to for @p text in a window of its own; false if there is none (yet). */
bool OpenLinkedPlace(const entry_ref& file, const char* text);

/**
 * The Organization (or Institution) named @p name in the same Library as @p file: its file name or its name (foaf:name) is the text. The Library of a file is the deepest Library of a
 * context that holds it (the Library of a context can be inside the default one); a file in no Library finds the organizations in its own folder. Files in the Trash do not count.
 */
bool FindOrganization(const entry_ref& file, const char* name, entry_ref* organization);

/** Whether @p attribute holds relations (a change of it can mean that a place was linked). */
bool IsRelationAttribute(const char* attribute);

}   // namespace shoji


/**
 * The label of a field that links somewhere: shown as a link (the color and the underline that Haiku has for links) with the cursor of a link while the field has a text to follow;
 * without a text it is a label as any other. A click posts SHOJI_MSG_LINK_CLICKED with the name of the attribute to the window, which opens the link (shoji::OpenLink).
 * The source of a Reference is the exception: without a text its label reads "Find source" and searches the web (the message has "search" set, see shoji::SearchForSource).
 */
class ShojiLinkLabel : public BView {
    public:
        enum { kClicked = 'SJlk' };

                            /** @param rightAligned the label ends at the field (the templates, whose labels are all right-aligned); else it starts at the left edge (the generated form) */
                            ShojiLinkLabel(const char* attribute, const char* text, bool rightAligned = true);

        virtual void        AttachedToWindow();
        virtual void        Draw(BRect updateRect);
        virtual void        MouseMoved(BPoint where, uint32 transit, const BMessage* dragMessage);
        virtual void        MouseDown(BPoint where);
        virtual void        Pulse();
        virtual BSize       MinSize();
        virtual BSize       MaxSize();
        virtual BSize       PreferredSize();

        /** the file that the form shows (a link that depends on other files, the organization or the abstract, looks for them from there) */
        void                SetFile(const entry_ref& file);
        /** For a field that only the window knows about (the place of a context): whether there is something to follow, whatever the field has as text. */
        void                SetFollowable(bool followable);

    private:
        /** whether the field has a text that can be followed (for an organization: whether there is one of that name; for an abstract: whether there is a file of it) */
        bool                _Active();
        /** whether the label offers a search instead: the source of a Reference, while the field is empty */
        bool                _Searches();

        BString             fAttribute;
        BString             fText;
        bool                fHover;
        bool                fWasActive;
        bool                fRightAligned;
        shoji::LinkKind     fKind;
        entry_ref           fFile;
        BString             fCheckedText;   // the text that the organization was looked for last (a query per change of the text, not per pulse)
        bool                fCheckedFound;
        bool                fSearchable;    // the file is a Reference and this is the label of its source
        bool                fSearched;      // what _Searches() said last (the label changes with it)
        int8                fFollowable = -1;   // SetFollowable(); -1: by the text of the field
};
