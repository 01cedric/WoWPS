#include "game/local_gameplay.hpp"
#include "game/local_services.hpp"
#include "game/local_client_table_import.hpp"
#include "game/local_world_event.hpp"
#include <limits>
#include <cassert>
#include <iostream>

using namespace wowee::game;

int main() {
    {
        unsigned rejected=0;
        const auto warn=[&](uint32_t,const char*){++rejected;};
        std::vector<LocalFactionTemplate> templates{{44},{0},{7},{12},{7}};
        localUniqueClientRows(templates,warn);
        assert(rejected==2 && templates.size()==2 && templates[0].id==12 && templates[1].id==44);
        std::vector<LocalHolidayDefinition> holidays(4);
        holidays[0].id=7;holidays[1].id=13;holidays[2].id=7;holidays[3].id=11;
        holidays[1].texture="winter";
        localUniqueClientRows(holidays,warn);
        assert(rejected==3 && holidays.size()==2 && holidays[0].id==11 && holidays[1].texture=="winter");
        std::vector<LocalFactionReputationBase> rows{{44},{11},{22},{44},{33},{55}};
        rows[1].parent=11;
        rows[1].base[0]=3000;
        rows[2].parent=12;
        rows[2].spilloverRateIn=-1.1f;
        rows[4].base[1]=43000;
        rows[5].spilloverRateOut=std::numeric_limits<float>::quiet_NaN();
        localPrepareReputationRows(rows,warn);
        assert(rejected==7 && rows.size()==3);
        assert(rows[0].factionId==11 && !rows[0].parent && rows[0].base[0]==3000);
        assert(rows[1].factionId==22 && rows[1].parent==12 && rows[1].spilloverRateIn==-1.1f);
        assert(rows[2].factionId==55 && rows[2].spilloverRateOut==0);
        std::cout<<"PASS duplicate factions and holidays, invalid spillover isolated, base reputation preserved\n";
    }

    LocalFactionReputationBase base;
    base.factionId=72;
    base.raceMasks={1u<<0,1u<<1,0,0};
    base.classMasks={0,0,0,0};
    base.base={3000,-3000,0,0};
    bool matched=false;
    assert(localFactionBaseReputation(base,1,1,&matched)==3000 && matched);
    assert(localFactionBaseReputation(base,2,1,&matched)==-3000 && matched);

    LocalRealmPlayer p;
    assert(localReputationStanding(p, 72) == 0);
    assert(localReputationRank(p, 72) == 3); // Neutral
    assert(localMeetsReputation(p, 72, 3));
    assert(!localMeetsReputation(p, 72, 4));

    assert(localChangeReputation(p, 72, 3000));
    assert(localReputationStanding(p, 72) == 3000);
    assert(localReputationRank(p, 72) == 4);
    assert(localMeetsReputation(p, 72, 4));
    assert(localReputationDiscountBasisPoints(localReputationRank(p, 72)) == 500);

    assert(localChangeReputation(p, 72, 6000));
    assert(localReputationRank(p, 72) == 5);
    assert(localReputationDiscountBasisPoints(localReputationRank(p, 72)) == 1000);

    assert(localChangeReputation(p, 21, -6000));
    assert(p.reputations.size() == 2);
    assert(p.reputations[0].factionId == 21 && p.reputations[1].factionId == 72);
    assert(localReputationRank(p, 21) == 1); // Hostile
    assert(validLocalReputations(p));

    assert(localChangeReputation(p, 72, 1000000));
    assert(localReputationStanding(p, 72) == 42999);
    assert(localReputationRank(p, 72) == 7);
    assert(localReputationDiscountBasisPoints(7) == 2000);
    assert(!localChangeReputation(p, 72, 1)); // already clamped

    LocalRealmPlayer invalid=p;
    invalid.reputations.push_back({72, 0});
    assert(!validLocalReputations(invalid));
    invalid=p; invalid.reputations[0].standing=-42001;
    assert(!validLocalReputations(invalid));

    LocalRealmPlayer full;
    for (uint32_t i=1;i<=kLocalMaxReputations;++i)
        assert(localChangeReputation(full, i, 1));
    assert(full.reputations.size()==kLocalMaxReputations);
    assert(!localChangeReputation(full, 999999, 1));
    assert(validLocalReputations(full));

    std::cout << "PASS 4.3 reputation core: standings/ranks/gates/clamps/bounds/discounts\n";
    return 0;
}
