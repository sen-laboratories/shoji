/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiNames.h"

#include <UnicodeChar.h>

#include <string.h>

namespace shoji {

BString
ComposeName(const char* first, const char* last)
{
    BString result(first != NULL ? first : "");
    const BString lastName(last != NULL ? last : "");
    if (!result.IsEmpty() && !lastName.IsEmpty())
        result << " ";
    result << lastName;
    return result;
}


// one word of a name: letters and digits of any script, and dashes (Anne-Marie), at least one letter or digit
static bool
IsNameWord(const char* start, const char* end)
{
    bool hasLetter = false;
    const char* at = start;
    while (at < end) {
        const char* before = at;
        const uint32 c = BUnicodeChar::FromUTF8(&at);
        if (at <= before || at > end)
            return false;
        if (c == '-')
            continue;
        if (!BUnicodeChar::IsAlNum(c))
            return false;
        hasLetter = true;
    }
    return hasLetter;
}


bool
SplitName(const char* full, BString* first, BString* last)
{
    if (full == NULL)
        return false;
    const char* space = strchr(full, ' ');
    if (space == NULL || space == full || strchr(space + 1, ' ') != NULL)
        return false;
    const char* end = full + strlen(full);
    if (!IsNameWord(full, space) || !IsNameWord(space + 1, end))
        return false;
    first->SetTo(full, space - full);
    last->SetTo(space + 1);
    return true;
}


void
NameLink::Remember(const char* full, const char* first, const char* last)
{
    fFull = full;
    fFirst = first;
    fLast = last;
}


// the full name was made of the first and the last name (or there is none): it may follow them, and they may follow it
bool
NameLink::_Linked() const
{
    return fFull.IsEmpty() || fFull == ComposeName(fFirst.String(), fLast.String());
}


bool
NameLink::FullChanged(const char* full, BString* first, BString* last)
{
    // the parts follow a full name that they were empty for, or that was made of them; not a full name that was there before them in another form
    const bool partsEmpty = fFirst.IsEmpty() && fLast.IsEmpty();
    const bool follow = partsEmpty || (!fFull.IsEmpty() && _Linked());
    BString newFirst, newLast;
    const bool split = follow && SplitName(full, &newFirst, &newLast);
    if (split && (newFirst != fFirst || newLast != fLast)) {
        *first = newFirst;
        *last = newLast;
        Remember(full, newFirst.String(), newLast.String());
        return true;
    }
    Remember(full, fFirst.String(), fLast.String());
    return false;
}


bool
NameLink::PartChanged(const char* first, const char* last, BString* full)
{
    const bool follow = _Linked();
    const BString composed = ComposeName(first, last);
    if (follow && composed != fFull) {
        *full = composed;
        Remember(composed.String(), first, last);
        return true;
    }
    Remember(fFull.String(), first, last);
    return false;
}


bool
NameLink::Prefill(const char* full, const char* first, const char* last, BString* newFirst, BString* newLast)
{
    if (full == NULL || full[0] == '\0' || (first != NULL && first[0] != '\0') || (last != NULL && last[0] != '\0'))
        return false;
    return SplitName(full, newFirst, newLast);
}

}	// namespace shoji
