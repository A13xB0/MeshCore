#include <gtest/gtest.h>
#include "helpers/RouteCollector.h"

using namespace mesh;

static const uint8_t kHash[MAX_HASH_SIZE] = {1, 2, 3, 4, 5, 6, 7, 8};
static const uint8_t kOther[MAX_HASH_SIZE] = {9, 9, 9, 9, 9, 9, 9, 9};

TEST(RouteCollector, KeepsEachDistinctRouteOnce) {
    RouteCollector<4> c;
    c.begin(kHash, 1000);
    const uint8_t viaWl[] = {0x82};
    const uint8_t direct[] = {0};
    EXPECT_TRUE(c.add(1, viaWl));
    EXPECT_TRUE(c.add(0, direct));
    EXPECT_FALSE(c.add(1, viaWl)) << "the same route twice is one route";
    EXPECT_EQ(c.count(), 2);
    EXPECT_EQ(c.route(0).path_len, 1);
    EXPECT_EQ(c.route(0).path[0], 0x82);
    EXPECT_EQ(c.route(1).path_len, 0);
}

TEST(RouteCollector, OnlyTheRequestBeingCollectedMatches) {
    RouteCollector<4> c;
    EXPECT_FALSE(c.matches(kHash)) << "nothing is collected before begin";
    c.begin(kHash, 1000);
    EXPECT_TRUE(c.matches(kHash));
    EXPECT_FALSE(c.matches(kOther));
    c.end();
    EXPECT_FALSE(c.matches(kHash));
    const uint8_t p[] = {0x82};
    EXPECT_FALSE(c.add(1, p)) << "a closed collection takes nothing";
}

TEST(RouteCollector, StopsWhenFull) {
    RouteCollector<2> c;
    c.begin(kHash, 1000);
    const uint8_t a[] = {0x01}, b[] = {0x02}, d[] = {0x03};
    EXPECT_TRUE(c.add(1, a));
    EXPECT_TRUE(c.add(1, b));
    EXPECT_FALSE(c.add(1, d));
    EXPECT_EQ(c.count(), 2);
}

TEST(RouteCollector, RejectsAnInvalidPath) {
    RouteCollector<4> c;
    c.begin(kHash, 1000);
    uint8_t big[MAX_PATH_SIZE * 2] = {0};
    EXPECT_FALSE(c.add(0xFF, big));
}

TEST(RouteCollector, EncodesVersionCountAndRoutes) {
    RouteCollector<4> c;
    c.begin(kHash, 1000);
    const uint8_t two[] = {0x82, 0x3b};
    const uint8_t direct[] = {0};
    c.add(2, two);
    c.add(0, direct);
    uint8_t buf[32];
    size_t n = c.encode(buf, sizeof(buf));
    const uint8_t want[] = {1, 2, 2, 0x82, 0x3b, 0};
    ASSERT_EQ(n, sizeof(want));
    EXPECT_EQ(memcmp(buf, want, n), 0);
}

TEST(RouteCollector, LeavesOutRoutesThatDoNotFit) {
    RouteCollector<4> c;
    c.begin(kHash, 1000);
    const uint8_t a[] = {0x01, 0x02, 0x03};
    const uint8_t b[] = {0x04, 0x05, 0x06};
    c.add(3, a);
    c.add(3, b);
    uint8_t buf[7];
    size_t n = c.encode(buf, sizeof(buf));
    EXPECT_EQ(n, 6u);
    EXPECT_EQ(buf[1], 1) << "the count is what was written, not what was held";
}

TEST(ReversePath, ReversesHopsAndKeepsTheirSize) {
    const uint8_t oneByte[] = {0x01, 0x02, 0x03};
    uint8_t out[8];
    EXPECT_EQ(reversePath(out, oneByte, 3), 3);
    EXPECT_EQ(out[0], 0x03);
    EXPECT_EQ(out[2], 0x01);

    // Two-byte hashes: hops swap, the bytes inside a hop stay in order.
    const uint8_t twoByte[] = {0xAA, 0xBB, 0xCC, 0xDD};
    const uint8_t len = (1 << 6) | 2;
    EXPECT_EQ(reversePath(out, twoByte, len), len);
    const uint8_t want[] = {0xCC, 0xDD, 0xAA, 0xBB};
    EXPECT_EQ(memcmp(out, want, 4), 0);
}

TEST(ParsePathBody, AcceptsAWellFormedBody) {
    const uint8_t body[] = {2, 0x82, 0x3b};
    uint8_t len;
    const uint8_t* path;
    ASSERT_TRUE(parsePathBody(body, sizeof(body), &len, &path));
    EXPECT_EQ(len, 2);
    EXPECT_EQ(path[0], 0x82);
}

TEST(ParsePathBody, RejectsAShortBodyOrStrayBytes) {
    uint8_t len;
    const uint8_t* path;
    const uint8_t shortBody[] = {2, 0x82};
    const uint8_t stray[] = {1, 0x82, 0x3b};
    EXPECT_FALSE(parsePathBody(shortBody, sizeof(shortBody), &len, &path));
    EXPECT_FALSE(parsePathBody(stray, sizeof(stray), &len, &path));
    EXPECT_FALSE(parsePathBody(nullptr, 0, &len, &path));
}

TEST(ParsePathBody, AllowsTheCiphersZeroPadding) {
    uint8_t body[12] = {1, 0x82};   // the rest zero, as the block pads it
    uint8_t len;
    const uint8_t* path;
    ASSERT_TRUE(parsePathBody(body, sizeof(body), &len, &path));
    EXPECT_EQ(len, 1);
    EXPECT_EQ(path[0], 0x82);
}

TEST(ParsePathBody, AcceptsTheZeroHopRoute) {
    const uint8_t body[] = {0};
    uint8_t len = 9;
    const uint8_t* path;
    ASSERT_TRUE(parsePathBody(body, sizeof(body), &len, &path));
    EXPECT_EQ(len, 0);
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
