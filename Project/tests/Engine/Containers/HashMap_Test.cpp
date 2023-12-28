#include "Engine/Containers/HashMap.hpp"

#include <gtest/gtest.h>

class FooTest : public testing::Test
{
protected:
    FooTest()
    {
    }

    ~FooTest() override
    {
    }

    void SetUp() override
    {
    }

    void TearDown() override
    {
    }
};

TEST_F(FooTest, MethodBarDoesAbc)
{
}

int main(int argc, char** argv)
{
	testing::InitGoogleTest(&argc, argv);
	return RUN_ALL_TESTS();
}