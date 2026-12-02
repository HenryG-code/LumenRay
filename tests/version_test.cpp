#include "lumenray/version.hpp"

#include <gtest/gtest.h>

// The smallest useful test: it proves the library links into a test binary, and that the version
// passed in from CMake reached the code.
TEST(Version, MatchesCMakeProjectVersion) { EXPECT_EQ(lumenray::version(), "0.0.1"); }
