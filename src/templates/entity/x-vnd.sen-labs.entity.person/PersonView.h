/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include "../../FormColumns.h"

/**
 * The template for people (entity/x-vnd.sen-labs.entity.person): a form of two columns, the attributes of a person (FOAF, schema.org and vCard) on the left, the lists
 * on the right (the accounts, the groups, the other pages of the person). The people of the People application of Haiku (application/x-person, legacy) have the
 * template of ContactView.
 */
class PersonView : public FormColumns {
    public:
        PersonView();
        virtual ~PersonView();
};
