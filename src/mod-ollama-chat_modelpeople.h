#ifndef COA_MODEL_PEOPLE_H
#define COA_MODEL_PEOPLE_H

#include "DBCStores.h"

// CoA's own townsfolk wear a player's model and get their looks from the realm (creature_display_preset), so the display
// table names no race for them: the model says whose it is. Null for anything else.
inline ChrRacesEntry const* PeopleOfPlayerModel(uint32 display, bool& female)
{
    if (display)
        for (ChrRacesEntry const* r : sChrRacesStore)
            if (r->RaceID && (r->model_m == display || r->model_f == display))
            {
                if (r->model_m != r->model_f)
                    female = r->model_f == display;
                return r;
            }
    return nullptr;
}

#endif
