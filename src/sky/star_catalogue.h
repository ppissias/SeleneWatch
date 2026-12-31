#pragma once

#include "sky/sky_vector.h"

#include <filesystem>
#include <string>
#include <vector>

// One star of the database.
struct CatalogueStar
{
    SkyVector direction{}; // Of length 1, J2000.
    double magnitude{0};
};

// Feature-124, Feature-144: reads the star database that comes with the plate solver ASTAP, on the
// observer's computer: D50 or one of its sisters, made from Gaia DR3. Nothing of it is
// part of SeleneWatch. The sky is cut into 36 rings from south to north and these into
// 1476 cells, one file for each. Only the files of the asked place are read.
class StarCatalogue
{
public:
    // The folder of ASTAP. Throws with the reason when there is no database that can be read.
    explicit StarCatalogue(const std::filesystem::path& folder);

    // All stars within this distance, and some beyond it. Throws when a file is missing or broken.
    [[nodiscard]] std::vector<CatalogueStar> around(const SkyVector& centre, double radiusDeg) const;

private:
    std::filesystem::path folder_;
    std::string name_; // For example d50.
};
