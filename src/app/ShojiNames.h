/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <String.h>

/**
 * The full name of a person and its first and last name (foaf:name, foaf:givenName, foaf:familyName) kept in step as they are edited, as far as that is sure:
 *
 *   - a full name that is the first and the last name with a space between them (or that is empty) follows them when they are typed
 *   - first and last names that are empty, or that the full name was made of, follow the full name when it is two words (letters, digits and dashes); the window
 *     asks only when the full name is entered, not while it is typed (on the way to "Gregor B. Rosenauer" it is "Gregor BRosenauer", two words as well)
 *   - a full name of another form (a title, a suffix, three words, a comma) is the user's: nothing is guessed from it, and it is not changed
 *
 * Names are not the same everywhere (the family name first, several family names, one name only): Haiku's Locale Kit says nothing about the order of names, and the
 * ICU of Haiku has no API for it, so nothing is done for a name that is not plainly two words.
 */
namespace shoji {

/** the first and the last name as a full name: both with a space between them, or the one that is there */
BString     ComposeName(const char* first, const char* last);

/** a full name that is two words, each of letters, digits and dashes (with at least one letter or digit), with one space between them: the first and the last name.
 *  false (and nothing set) for anything else */
bool        SplitName(const char* full, BString* first, BString* last);

/** The three name fields as they were before the last change, and what follows from a change of one of them. */
class NameLink {
    public:
        /** the texts of the fields as they are now (when the form was filled, after a change from outside, after Revert) */
        void        Remember(const char* full, const char* first, const char* last);

        /** The full name was changed to @p full: @p first and @p last are set (and true returned) when they follow it. */
        bool        FullChanged(const char* full, BString* first, BString* last);
        /** The first or the last name was changed: @p full is set (and true returned) when it follows them. */
        bool        PartChanged(const char* first, const char* last, BString* full);

        /** A file whose full name is two words and that has no first and last name: the parts to fill in (true), nothing else. */
        static bool Prefill(const char* full, const char* first, const char* last, BString* newFirst, BString* newLast);

    private:
        bool        _Linked() const;

        BString     fFull;
        BString     fFirst;
        BString     fLast;
};

}	// namespace shoji
