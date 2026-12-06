#include <gtest/gtest.h>

#include <core/tagged_union/variant.h>

// ------------------- Converting constructor ------------------

TEST(VariantConstructor, DefaultConstructsFirstAlternative) {
	qx::variant<int, float, double> v;
	EXPECT_EQ(qx::get<0>(v), 0);
}

TEST(VariantConstructor, ExplicitInt) {
	qx::variant<int, float, double> v(42);
	EXPECT_EQ(qx::get<int>(v), 42);
}

TEST(VariantConstructor, ExplicitFloat) {
	qx::variant<int, float, double> v(3.14f);
	EXPECT_EQ(qx::get<float>(v), 3.14f);
}

TEST(VariantConstructor, ExplicitString) {
	qx::variant<int, std::string, double> v(std::string("hello"));
	EXPECT_EQ(qx::get<std::string>(v), "hello");
}

// ------------------- Copy constructor -----------------------

TEST(VariantCopyConstructor, CopiesInt) {
	qx::variant<int, float, double> a(7);
	qx::variant<int, float, double> b(a);
	EXPECT_EQ(qx::get<int>(b), 7);
}

TEST(VariantCopyConstructor, CopiesStringAndIsIndependent) {
	qx::variant<int, std::string> a(std::string("copy me"));
	qx::variant<int, std::string> b(a);
	EXPECT_EQ(qx::get<std::string>(b), "copy me");
	qx::get<std::string>(b) += " mutated";
	EXPECT_EQ(qx::get<std::string>(a), "copy me"); // original unchanged
}

// ------------------- Converting assignment ------------------

TEST(VariantConvertingAssignment, AssignsAcrossTypes) {
	qx::variant<int, std::string, float> v;
	EXPECT_EQ(qx::get<int>(v), 0);
	v = 42;
	EXPECT_EQ(qx::get<int>(v), 42);
	v = std::string("hello");
	EXPECT_EQ(qx::get<std::string>(v), "hello");
	v = 3.14159f;
	EXPECT_EQ(qx::get<float>(v), 3.14159f);
}

// ------------------- swap -----------------------------------

TEST(VariantSwap, DifferentAlternatives) {
	qx::variant<int, std::vector<int>> v1{
	    2
    },
	    v2{std::vector{1, 2, 3, 4}};
	EXPECT_EQ(qx::get<0>(v1), 2);
	EXPECT_EQ(qx::get<1>(v2), (std::vector<int>{1, 2, 3, 4}));
	v1.swap(v2);
	EXPECT_EQ(qx::get<1>(v1), (std::vector<int>{1, 2, 3, 4}));
	EXPECT_EQ(qx::get<0>(v2), 2);
}

TEST(VariantSwap, SameAlternative) {
	qx::variant<int, std::string> v1{std::string("hello")}, v2{std::string("world")};
	v1.swap(v2);
	EXPECT_EQ(qx::get<std::string>(v1), "world");
	EXPECT_EQ(qx::get<std::string>(v2), "hello");
}

// ------------------- Copy assignment ------------------------

TEST(VariantCopyAssignment, SameIndex) {
	qx::variant<std::string, float> v;
	EXPECT_EQ(qx::get<std::string>(v), "");
	qx::variant<std::string, float> w(std::string("hello"));
	v = w;
	EXPECT_EQ(qx::get<0>(v), "hello");
	EXPECT_EQ(qx::get<0>(w), "hello"); // source unchanged
}

TEST(VariantCopyAssignment, DifferentIndex) {
	qx::variant<std::vector<int>, int> v1{
	    std::vector{1, 2, 3, 4, 5}
    },
	    v2{42};
	EXPECT_EQ(v1.index(), 0u);
	EXPECT_EQ(v2.index(), 1u);
	v1 = v2;
	EXPECT_EQ(v1.index(), 1u);
	EXPECT_EQ(qx::get<1>(v1), 42);
}

// ------------------- Move assignment ------------------------
// TODO: Fix VariantMoveAssignment tests
/*
TEST(VariantMoveAssignment, SameIndex) {
    qx::variant<std::vector<int>, std::string> v;
    EXPECT_TRUE(qx::get<0>(v).empty());
    qx::variant<std::vector<int>, std::string> w{
        std::vector{1, 2, 3, 4, 5}
    };
    v = std::move(w);
    ASSERT_EQ(qx::get<0>(v).size(), 5u);
    for (size_t i{0}; i < 5; ++i)
        EXPECT_EQ(qx::get<0>(v)[i], static_cast<int>(i + 1));
    EXPECT_TRUE(qx::get<0>(w).empty()); // moved-from is empty
}

TEST(VariantMoveAssignment, DifferentIndex) {
    qx::variant<std::vector<int>, std::string> v{
        std::vector{1, 2, 3, 4, 5}
    };
    EXPECT_EQ(v.index(), 0u);
    qx::variant<std::vector<int>, std::string> w{std::string("hello")};
    EXPECT_EQ(w.index(), 1u);
    v = std::move(w);
    EXPECT_EQ(v.index(), 1u);
    EXPECT_EQ(qx::get<1>(v), "hello");
    EXPECT_EQ(w.index(), 1u);
    EXPECT_TRUE(qx::get<1>(w).empty()); // moved-from string is empty
}
*/