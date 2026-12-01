#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "treemk/slug.hpp"
#include "treemk/tokens.hpp"

TEST_CASE("smoke: core slug rules from docs/specs/links.md") {
    using treemk::core::headingSlug;
    CHECK(headingSlug("Hello World") == "hello-world");
    CHECK(headingSlug("  Spaced   Out  ") == "spaced-out");
    CHECK(headingSlug("Version 2.0 (beta)") == "version-20-beta");
    CHECK(headingSlug("!!!") == "");
    CHECK(headingSlug("Under_scores and-dashes") == "under_scores-and-dashes");
}

TEST_CASE("smoke: theme tokens match tests/baselines/theme/colors.md") {
    using namespace treemk::core::palette;
    CHECK(kLightBackground.r == 252);
    CHECK(kLightText.g == 70);
    CHECK(kDarkBackground.b == 45);
    CHECK(kSolarizedDarkText.r == 131);
    CHECK(kSepiaBackground.r == 248);
}
