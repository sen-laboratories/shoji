/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include "../../FormColumns.h"

/**
 * The template for institutions (entity/x-vnd.sen-labs.entity.institution): a university, institute or any other organization of research and education, as the Research
 * Organization Registry (ROR) and OpenAlex describe it. A form of two columns, as the one of a person: the attributes on the left, the lists on the right (the other names,
 * the kinds, the topics and where else it is known). The labels of the homepage, the e-mail address and the city are links, as in the form of a person, and so is the
 * semantic type.
 */
class InstitutionView : public FormColumns {
    public:
        InstitutionView();
        virtual ~InstitutionView();
};
