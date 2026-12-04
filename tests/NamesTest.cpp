/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */

// The names of a person in Shoji (src/app/ShojiNames.h): needs Haiku (BUnicodeChar), no window.
//   g++ -std=c++17 -Wall -I src/app tests/NamesTest.cpp src/app/ShojiNames.cpp -lbe -o /tmp/names-test && /tmp/names-test

#include "ShojiNames.h"

#include <stdio.h>
#include <string>

static int sChecks = 0, sFailures = 0;
#define CHECK(x) do { sChecks++; if (!(x)) { sFailures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static std::string Split(const char* full)
{
	BString first, last;
	if (!shoji::SplitName(full, &first, &last))
		return "-";
	return std::string(first.String()) + "|" + last.String();
}


int main()
{
	// composing
	CHECK(shoji::ComposeName("Ada", "Lovelace") == "Ada Lovelace");
	CHECK(shoji::ComposeName("Ada", "") == "Ada");
	CHECK(shoji::ComposeName("", "Lovelace") == "Lovelace");
	CHECK(shoji::ComposeName(NULL, NULL) == "");

	// splitting: two words of letters, digits and dashes, nothing else
	CHECK(Split("Ada Lovelace") == "Ada|Lovelace");
	CHECK(Split("Anne-Marie Dupont-Moretti") == "Anne-Marie|Dupont-Moretti");
	CHECK(Split("Zoë Ölçer") == "Zoë|Ölçer");
	CHECK(Split("Дмитрий Шостакович") == "Дмитрий|Шостакович");
	CHECK(Split("Dr. Ada") == "-");
	CHECK(Split("Ada King Lovelace") == "-");
	CHECK(Split("Lovelace, Ada") == "-");
	CHECK(Split("Ada O'Brien") == "-");
	CHECK(Split("Ada  Lovelace") == "-");
	CHECK(Split(" Ada") == "-");
	CHECK(Split("Ada ") == "-");
	CHECK(Split("Ada") == "-");
	CHECK(Split("- Lovelace") == "-");
	CHECK(Split("") == "-");
	CHECK(Split(NULL) == "-");

	// prefill: only when both parts are empty and the full name splits
	BString first, last, full;
	CHECK(shoji::NameLink::Prefill("Ada Lovelace", "", "", &first, &last) && first == "Ada" && last == "Lovelace");
	CHECK(!shoji::NameLink::Prefill("Ada Lovelace", "Augusta", "", &first, &last));
	CHECK(!shoji::NameLink::Prefill("Dr. Ada Lovelace", "", "", &first, &last));
	CHECK(!shoji::NameLink::Prefill("", "", "", &first, &last));

	// a new person: typing the first and the last name makes the full name
	{
		shoji::NameLink link;
		link.Remember("", "", "");
		CHECK(link.PartChanged("A", "", &full) && full == "A");
		CHECK(link.PartChanged("Ada", "", &full) && full == "Ada");
		CHECK(link.PartChanged("Ada", "L", &full) && full == "Ada L");
		CHECK(link.PartChanged("Ada", "Lovelace", &full) && full == "Ada Lovelace");
		// and changing one of them keeps it in step
		CHECK(link.PartChanged("Augusta", "Lovelace", &full) && full == "Augusta Lovelace");
		// a full name that is still made of them: the parts follow it
		CHECK(link.FullChanged("Augusta King", &first, &last) && first == "Augusta" && last == "King");
		// the full name gets a title: its structure changed, the parts stay
		CHECK(!link.FullChanged("Dr. Augusta King", &first, &last));
		// and from now on the parts do not change the full name
		CHECK(!link.PartChanged("Ada", "King", &full));
		CHECK(!link.FullChanged("Dr. Ada King", &first, &last));
	}

	// a full name typed first: the parts follow while it has two plain words
	{
		shoji::NameLink link;
		link.Remember("", "", "");
		CHECK(!link.FullChanged("Ada", &first, &last));
		CHECK(link.FullChanged("Ada L", &first, &last) && first == "Ada" && last == "L");
		CHECK(link.FullChanged("Ada Lovelace", &first, &last) && first == "Ada" && last == "Lovelace");
		// a third word: not split, the parts keep the last good split
		CHECK(!link.FullChanged("Ada Lovelace King", &first, &last));
	}

	// a full name of another form than the parts (from a file): nothing follows
	{
		shoji::NameLink link;
		link.Remember("Lovelace, Ada", "Ada", "Lovelace");
		CHECK(!link.PartChanged("Augusta", "Lovelace", &full));
		CHECK(!link.FullChanged("Ada Lovelace", &first, &last));
	}

	// a full name with empty parts (from a file, not prefilled): the parts follow a full name that splits
	{
		shoji::NameLink link;
		link.Remember("Dr. Ada Lovelace", "", "");
		CHECK(!link.FullChanged("Dr. Ada Lovelace-King", &first, &last));
		CHECK(link.FullChanged("Ada Lovelace", &first, &last) && first == "Ada" && last == "Lovelace");
	}

	// a middle initial added to a full name made of the parts (the window asks when the full name is entered): three words, the parts stay
	{
		shoji::NameLink link;
		link.Remember("Gregor Rosenauer", "Gregor", "Rosenauer");
		CHECK(!link.FullChanged("Gregor B. Rosenauer", &first, &last));
		// (what typing would have passed on the way, and why the window does not ask while the full name is typed)
		shoji::NameLink typing;
		typing.Remember("Gregor Rosenauer", "Gregor", "Rosenauer");
		CHECK(typing.FullChanged("Gregor BRosenauer", &first, &last) && last == "BRosenauer");
	}

	printf("%d checks, %d failures\n", sChecks, sFailures);
	return sFailures == 0 ? 0 : 1;
}
