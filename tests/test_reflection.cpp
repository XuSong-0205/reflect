/**
 * @file test_reflection.cpp
 * @brief 反射库完整测试
 */

#include <iostream>
#include <filesystem>
#include <span>
#include "../reflect/reflect.hpp"
#include "test.h"


 //using namespace reflect;
using reflect::Reflection;
using reflect::serialize_binary;
using reflect::deserialize_binary;
using reflect::serialize_to_file;
using reflect::deserialize_from_file;

// ============================================================================
// 定义测试类
// ============================================================================

struct Address {
    std::string street;
    std::string city;
    std::shared_ptr<uint32_t> zipcode;

    // 默认构造函数
    Address() = default;

    // 带参数的构造函数（用于初始化）
    Address(std::string s, std::string c, std::shared_ptr<uint32_t> z)
        : street(std::move(s)), city(std::move(c)), zipcode(std::move(z)) {
    }

    void set_zip(uint32_t z) { *zipcode = z; }
    uint32_t get_zip() const { return *zipcode; }
    std::string full_address() const { return street + ", " + city; }
};

REFLECT_FIELDS(Address, &Address::street, &Address::city, &Address::zipcode);
REFLECT_METHODS(Address, &Address::set_zip, &Address::get_zip, &Address::full_address);

struct Person {
    std::string name;
    int age;
    double salary;
    std::vector<Address> addresses;

    void birthday() { ++age; }
    double calc_tax(double rate) const { return salary * rate; }
    std::string introduce() const { return "I am " + name + ", " + std::to_string(age) + " years old"; }
    void add_address(const Address& addr) { addresses.push_back(addr); }
};

REFLECT_FIELDS(Person, &Person::name, &Person::age, &Person::salary, &Person::addresses);
REFLECT_METHODS(Person, &Person::birthday, &Person::calc_tax, &Person::introduce, &Person::add_address);

// ============================================================================
// 测试函数
// ============================================================================

void test_basic_reflection() {
    std::cout << "=== Test 1: Basic Reflection Info ===" << std::endl;

    static_assert(reflect::field_count_v<Person> == 4);
    static_assert(reflect::method_count_v<Person> == 4);
    static_assert(reflect::HasReflection<Person>);
    static_assert(!reflect::HasReflection<int>);

    constexpr const auto& var_names = reflect::field_names<Person>();
    static_assert(var_names.size() == 4);
    static_assert(var_names[0] == "name");
    static_assert(var_names[1] == "age");
    static_assert(var_names[2] == "salary");
    static_assert(var_names[3] == "addresses");

    constexpr const auto& func_names = reflect::method_names<Person>();
    static_assert(func_names.size() == 4);
    static_assert(func_names[0] == "birthday");
    static_assert(func_names[1] == "calc_tax");
    static_assert(func_names[2] == "introduce");
    static_assert(func_names[3] == "add_address");

    std::cout << "Person has " << reflect::field_count_v<Person> << " fields" << std::endl;
    std::cout << "Person has " << reflect::method_count_v<Person> << " methods" << std::endl;
    std::cout << "[ok] Basic reflection info correct" << std::endl;
}

void test_dynamic_string_call() {
    std::cout << "\n=== Test 2: Dynamic String-based Call ===" << std::endl;

    Person p{ "李四", 30, 20000.0, {} };

    Reflection<Person>::call(&p, "birthday");
    std::cout << "After birthday: age = " << p.age << " (expected 31)" << std::endl;
    REFLECT_CHECK(p.age == 31);

    std::any tax_result = Reflection<Person>::call(&p, "calc_tax", 0.2);
    double tax = std::any_cast<double>(tax_result);
    std::cout << "Tax (20% of 20000): " << tax << " (expected 4000)" << std::endl;
    REFLECT_CHECK(tax == 4000.0);

    std::any intro = Reflection<Person>::call(&p, "introduce");
    std::string intro_str = std::any_cast<std::string>(intro);
    std::cout << "Introduction: " << intro_str << std::endl;

    auto tax2 = Reflection<Person>::call<"calc_tax">(&p, 0.1);
    std::cout << "Tax (10% of 20000): " << tax2 << " (expected 2000)" << std::endl;

    std::cout << "[ok] Dynamic string call works" << std::endl;
}

void test_serialization() {
    std::cout << "\n=== Test 3: Binary Serialization ===" << std::endl;

    Address addr1{ "长安街1号", "北京", std::make_shared<uint32_t>(100000) };
    Address addr2{ "南京路2号", "上海", std::make_shared<uint32_t>(200000) };

    Person p{ "王五", 25, 12000.0, {} };
    p.addresses.push_back(std::move(addr1));
    p.addresses.push_back(std::move(addr2));

    auto data = serialize_binary(p);
    std::cout << "Serialized size: " << data.size() << " bytes" << std::endl;

    Person p2 = deserialize_binary<Person>(data);
    std::cout << "De serialized: " << p2.name << ", " << p2.age << " years old" << std::endl;
    std::cout << "Addresses count: " << p2.addresses.size() << std::endl;

    REFLECT_CHECK(p2.name == p.name);
    REFLECT_CHECK(p2.age == p.age);
    REFLECT_CHECK(p2.addresses.size() == 2);
    REFLECT_CHECK(*p2.addresses[0].zipcode == 100000);

    std::span<const uint8_t> data_span(data);
    Person p_span = deserialize_binary<Person>(data_span);
    REFLECT_CHECK(p_span.name == p.name);
    REFLECT_CHECK(p_span.addresses.size() == 2);

    std::cout << "[ok] Serialization works" << std::endl;
}

struct Mixed {
    std::optional<int> opt;
    std::variant<int, std::string> var;
    std::map<std::string, int> scores;
    std::array<int, 3> triple;
};

REFLECT_FIELDS(Mixed, &Mixed::opt, &Mixed::var, &Mixed::scores, &Mixed::triple);

void test_serialization_containers() {
    std::cout << "\n=== Test 14: Optional / Variant / Map / Array ===" << std::endl;

    Mixed value;
    value.opt = 7;
    value.var = std::string("hello");
    value.scores = { { "a", 1 }, { "b", 2 } };
    value.triple = { 3, 4, 5 };

    Mixed copy = deserialize_binary<Mixed>(serialize_binary(value));
    REFLECT_CHECK(copy.opt.has_value() && *copy.opt == 7);
    REFLECT_CHECK(copy.var.index() == 1);
    REFLECT_CHECK(std::get<std::string>(copy.var) == "hello");
    REFLECT_CHECK(copy.scores == value.scores);
    REFLECT_CHECK(copy.triple == value.triple);

    value.opt = std::nullopt;
    value.var = 42;
    value.scores.clear();
    copy = deserialize_binary<Mixed>(serialize_binary(value));
    REFLECT_CHECK(!copy.opt.has_value());
    REFLECT_CHECK(copy.var.index() == 0);
    REFLECT_CHECK(std::get<int>(copy.var) == 42);
    REFLECT_CHECK(copy.scores.empty());

    std::cout << "[ok] Optional / variant / map / array work" << std::endl;
}

void test_file_io() {
    std::cout << "\n=== Test 4: File I/O ===" << std::endl;

    std::string test_file = (std::filesystem::current_path() / "test_person.bin").string();

    Person p{ "赵六", 35, 30000.0, {} };
    p.addresses.push_back(Address{ "测试路", "测试市", std::make_shared<uint32_t>(12345) });

    serialize_to_file(p, test_file);
    std::cout << "Written to " << test_file << std::endl;

    Person p2 = deserialize_from_file<Person>(test_file);
    std::cout << "Read from file: " << p2.name << ", " << p2.age << " years old" << std::endl;

    REFLECT_CHECK(p2.name == p.name);
    REFLECT_CHECK(p2.salary == p.salary);

    // string_view 不要求以 0 结尾，读取文件时不能用 data() 直接当 C 字符串
    std::string path_storage = test_file + "GARBAGE";
    std::string_view path_view(path_storage.data(), test_file.size());
    Person p3 = deserialize_from_file<Person>(path_view);
    REFLECT_CHECK(p3.name == p.name);

    std::filesystem::remove(test_file);

    std::cout << "[ok] File I/O works" << std::endl;
}

void test_address_reflection() {
    std::cout << "\n=== Test 5: Address Class Reflection ===" << std::endl;

    Address addr{ "测试街", "测试市", std::make_shared<uint32_t>(99999) };

    std::any zip1 = Reflection<Address>::call(&addr, "get_zip");
    std::cout << "Original zip: " << std::any_cast<uint32_t>(zip1) << std::endl;

    Reflection<Address>::call(&addr, "set_zip", uint32_t(88888));

    std::any zip2 = Reflection<Address>::call(&addr, "get_zip");
    std::cout << "New zip: " << std::any_cast<uint32_t>(zip2) << " (expected 88888)" << std::endl;

    std::any full = Reflection<Address>::call(&addr, "full_address");
    std::cout << "Full address: " << std::any_cast<std::string>(full) << std::endl;

    std::cout << "[ok] Address reflection works" << std::endl;
}

void test_error_handling() {
    std::cout << "\n=== Test 6: Error Handling ===" << std::endl;

    Person p{ "测试", 20, 1000.0, {} };

    try {
        Reflection<Person>::call(&p, "nonexistent");
        REFLECT_CHECK(false);
    }
    catch (const std::runtime_error& e) {
        std::cout << "[ok] Caught expected error: " << e.what() << std::endl;
    }

    try {
        Reflection<Person>::call(&p, "calc_tax");
        REFLECT_CHECK(false);
    }
    catch (const std::runtime_error& e) {
        std::cout << "[ok] Caught arg count error: " << e.what() << std::endl;
    }

    try {
        auto p2 = deserialize_from_file<Person>("nonexistent_file.bin");
        REFLECT_CHECK(false);
    }
    catch (const std::runtime_error& e) {
        std::cout << "[ok] Caught file error: " << e.what() << std::endl;
    }
}


struct TestA
{
    int a = 1;
    int b = 2;

    virtual ~TestA() {}
    virtual void foo() const {
        std::cout << "TestA::foo" << std::endl;
    }
};

REFLECT_FIELDS(TestA, &TestA::a, &TestA::b);
REFLECT_METHODS(TestA, &TestA::foo);

struct TestB : public TestA
{
    virtual ~TestB() {}
    virtual void foo() const override {
        std::cout << "TestB::foo" << std::endl;
    }
};

REFLECT_METHODS(TestB, &TestB::foo);

void test_call_virtual() {
    std::cout << "\n=== Test 7: Call Virtual Method ===" << std::endl;

    TestA a;
    TestB b;

    std::cout << "call virtual method: " << std::endl;
    Reflection<TestA>::call<"foo">(a);
    Reflection<TestA>::call<"foo">(b);
    Reflection<TestB>::call<"foo">(b);

    std::cout << "call virtual method: " << std::endl;
    Reflection<TestA>::call(&a, "foo");
    Reflection<TestA>::call(&b, "foo");
    Reflection<TestB>::call(&b, "foo");

    std::cout << "[ok] Virtual method call works" << std::endl;
}

void test_call_as()
{
    std::cout << "\n=== Test 8: Call Typed ===" << std::endl;

    Person p{ "王五", 36, 50000.0, {} };

    std::cout << "call virtual method: " << std::endl;
    Reflection<Person>::call_as<void>(p, "birthday");

    double v1 = Reflection<Person>::call_as<double>(p, "calc_tax", 0.5);
    std::cout << "Reflection<Person>::call_as<double>(p, calc_tax, 0.5): " << v1 << "\n";

    std::string s1 = Reflection<Person>::call_as<std::string>(p, "introduce");
    std::cout << "Reflection<Person>::call_as<std::string>(p, introduce): " << s1 << "\n";


    std::cout << "[ok] Call Typed works" << std::endl;
}

struct TestC {
    int a = 1;
    double b = 3.14;
    std::string c = "qiong";

    void foo_a() const { std::cout << "TestC::foo_a\n"; }
	void foo_b() const { std::cout << "TestC::foo_b\n"; }
    void foo_c() const { std::cout << "TestC::foo_c\n"; }
};

REFLECT_FIELDS(TestC, &TestC::a, &TestC::b, &TestC::c);
REFLECT_METHODS(TestC, &TestC::foo_a, &TestC::foo_b, &TestC::foo_c);

void test_foreach_struct_members() {
	std::cout << "\n=== Test 9: Foreach Struct Members ===" << std::endl;

    TestC c;
    constexpr const auto& func_names = reflect::method_names<TestC>();
    for (auto name : func_names) {
        Reflection<TestC>::call(c, name);
    }

	std::cout << "[ok] Foreach Struct Members works" << std::endl;
}

namespace reflect_test_ns {

struct Namespaced {
    int value = 10;
    int get_value() const { return value; }
    void set_value(int v) { value = v; }
};

} // namespace reflect_test_ns

REFLECT_FIELDS(reflect_test_ns::Namespaced, &reflect_test_ns::Namespaced::value);
REFLECT_METHODS(reflect_test_ns::Namespaced, &reflect_test_ns::Namespaced::get_value, &reflect_test_ns::Namespaced::set_value);

struct SpacedFields {
    int alpha = 1;
    int beta = 2;
};

REFLECT_FIELDS(SpacedFields, &SpacedFields::alpha , &SpacedFields::beta);

struct RvalueParameter {
    int length = 0;
    void take(std::string&& s) { length = static_cast<int>(s.size()); }
};

REFLECT_METHODS(RvalueParameter, &RvalueParameter::take);

struct FunctionsOnly {
    int hidden = 5;
    void ping() {}
};

REFLECT_METHODS(FunctionsOnly, &FunctionsOnly::ping);

void test_namespace_and_whitespace_names() {
    std::cout << "\n=== Test 10: Namespace and Whitespace Names ===" << std::endl;

    static_assert(reflect::field_names<reflect_test_ns::Namespaced>()[0] == "value");
    static_assert(reflect::method_names<reflect_test_ns::Namespaced>()[0] == "get_value");
    static_assert(reflect::method_names<reflect_test_ns::Namespaced>()[1] == "set_value");
    static_assert(reflect::field_names<SpacedFields>()[0] == "alpha");
    static_assert(reflect::field_names<SpacedFields>()[1] == "beta");

    reflect_test_ns::Namespaced n;
    REFLECT_CHECK(std::any_cast<int>(Reflection<reflect_test_ns::Namespaced>::call(n, "get_value")) == 10);
    Reflection<reflect_test_ns::Namespaced>::call(n, "set_value", 33);
    REFLECT_CHECK(n.value == 33);
    REFLECT_CHECK(Reflection<reflect_test_ns::Namespaced>::call<"get_value">(n) == 33);

    std::cout << "[ok] Namespace and whitespace names work" << std::endl;
}

void test_rvalue_parameter() {
    std::cout << "\n=== Test 11: Rvalue Reference Parameter ===" << std::endl;

    RvalueParameter r;
    Reflection<RvalueParameter>::call(r, "take", std::string("hello"));
    REFLECT_CHECK(r.length == 5);

    Reflection<RvalueParameter>::call_as<void>(r, "take", std::string("hello!"));
    REFLECT_CHECK(r.length == 6);

    std::string lvalue = "x";
    bool threw = false;
    try {
        Reflection<RvalueParameter>::call(r, "take", lvalue);
    }
    catch (const std::runtime_error&) {
        threw = true;
    }
    REFLECT_CHECK(threw);

    std::cout << "[ok] Rvalue reference parameter works" << std::endl;
}

void test_serialization_guards() {
    std::cout << "\n=== Test 12: Serialization Guards ===" << std::endl;

    static_assert(reflect::HasReflection<FunctionsOnly>);
    static_assert(reflect::field_count_v<FunctionsOnly> == 0);

    auto data = serialize_binary(Person{ "测试", 20, 1000.0, {} });
    data.push_back(0);
    bool threw = false;
    try {
        (void)deserialize_binary<Person>(data);
    }
    catch (const std::runtime_error&) {
        threw = true;
    }
    REFLECT_CHECK(threw);

    auto truncated = serialize_binary(42);
    truncated.pop_back();
    threw = false;
    try {
        (void)deserialize_binary<int>(truncated);
    }
    catch (const std::runtime_error&) {
        threw = true;
    }
    REFLECT_CHECK(threw);

    std::vector<uint8_t> bad_length = { 0xFF, 0xFF, 0xFF, 0xFF };
    threw = false;
    try {
        std::string str;
        reflect::BinaryDeserializer des(bad_length);
        des.read(str);
    }
    catch (const std::runtime_error&) {
        threw = true;
    }
    REFLECT_CHECK(threw);

    std::cout << "[ok] Serialization guards work" << std::endl;
}

void test_public_metadata() {
    std::cout << "\n=== Test 13: Public Metadata ===" << std::endl;

    static_assert(reflect::field_count_v<Person> == 4);
    static_assert(reflect::method_count_v<Person> == 4);
    static_assert(reflect::field_names<Person>()[0] == "name");
    static_assert(reflect::method_names<Person>()[0] == "birthday");

    Person p{ "meta", 20, 100.0, {} };
    size_t count = 0;
    reflect::for_each_field(p, [&](std::string_view name, auto& value) {
        ++count;
        if (name == "age") {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(value)>, int>) value = 21;
        }
    });
    REFLECT_CHECK(count == 4);
    REFLECT_CHECK(p.age == 21);

    const Person& cp = p;
    size_t const_count = 0;
    reflect::for_each_field(cp, [&](std::string_view, const auto&) { ++const_count; });
    REFLECT_CHECK(const_count == 4);

    std::cout << "[ok] Public metadata works" << std::endl;
}


int test_reflection_main() {
    std::cout << "========================================" << std::endl;
    std::cout << "Reflect-Serializer Library Test Suite" << std::endl;
    std::cout << "========================================" << std::endl;

    try {
        test_basic_reflection();
        test_dynamic_string_call();
        test_serialization();
        test_file_io();
        test_address_reflection();
        test_error_handling();
        test_call_virtual();
        test_call_as();
        test_foreach_struct_members();
        test_namespace_and_whitespace_names();
        test_rvalue_parameter();
        test_serialization_guards();
        test_public_metadata();
        test_serialization_containers();

        std::cout << "\n========================================" << std::endl;
        std::cout << "All tests passed! [ok]" << std::endl;
        std::cout << "========================================" << std::endl;
        return 0;
    }
    catch (const std::exception& e) {
        std::cerr << "Test failed: " << e.what() << std::endl;
        return 1;
    }
}
