/**
 * @file test_performance.cpp
 * @brief 反射库性能测试 - 对比直接调用、静态调用、动态调用
 */

#include <iostream>
#include <chrono>
#include <vector>
#include <random>
#include <iomanip>
#include <limits>
#include "../reflect/reflect.hpp"
#include "test.h"

using namespace reflect;
using namespace std::chrono;

// ============================================================================
// 测试类定义
// ============================================================================

struct Calculator {
    double value;

    Calculator(double val = 0.0) : value(val) {}

    // 无参函数
    void reset() { value = 0.0; }

    // 单参函数
    void add(double x) { value += x; }

    // 多参函数
    double compute(double a, double b, double c) const {
        return value + a * b + c;
    }

    // 虚函数（测试多态开销）
    virtual double virtual_compute(double x) const {
        return value + x;
    }
};

REFLECT_VARS(Calculator, &Calculator::value);
REFLECT_FUNCS(Calculator, &Calculator::reset, &Calculator::add, &Calculator::compute, &Calculator::virtual_compute);

// 派生类（测试虚函数）
struct AdvancedCalculator : Calculator {
    double virtual_compute(double x) const override {
        return value * 2 + x;
    }
};

// ============================================================================
// 性能测试工具
// ============================================================================

// 通过 volatile 读取阻止编译器删除没有观测点的计算
template<typename T>
inline void do_not_optimize(const T& value) {
    volatile const unsigned char* p = reinterpret_cast<volatile const unsigned char*>(&value);
    (void)*p;
}

// 每个场景在 setup 之后重复 repeats 次，取最好成绩（ns/call）
template<typename Setup, typename Func>
double measure_best_ns(Setup&& setup, Func&& func, int iterations, int repeats = 3) {
    double best = (std::numeric_limits<double>::max)();
    for (int repeat = 0; repeat < repeats; ++repeat) {
        setup();
        const auto start = steady_clock::now();
        for (int i = 0; i < iterations; ++i) {
            func();
        }
        const auto end = steady_clock::now();
        const double ns_per_call = duration<double, std::nano>(end - start).count() / iterations;
        if (ns_per_call < best) best = ns_per_call;
    }
    return best;
}

// ============================================================================
// 具体性能测试
// ============================================================================

void test_no_arg_call() {
    std::cout << "\n=== Test 1: No-Argument Function (reset()) ===" << std::endl;
    constexpr int ITERATIONS = 10'000'000;

    Calculator calc;
    auto setup = [&]() { calc = Calculator{}; };

    // 1. 直接调用
    auto t1 = measure_best_ns(setup, [&]() {
        calc.reset();
        do_not_optimize(calc.value);
    }, ITERATIONS);

    // 2. 静态反射调用
    auto t2 = measure_best_ns(setup, [&]() {
        Reflection<Calculator>::static_call<"reset">(calc);
        do_not_optimize(calc.value);
    }, ITERATIONS);

    // 3. 动态反射调用
    auto t3 = measure_best_ns(setup, [&]() {
        auto result = Reflection<Calculator>::call(calc, "reset");
        do_not_optimize(result);
        do_not_optimize(calc.value);
    }, ITERATIONS);

    // 4. 动态反射调用（类型化快速路径）
    auto t4 = measure_best_ns(setup, [&]() {
        Reflection<Calculator>::call_typed<void>(calc, "reset");
        do_not_optimize(calc.value);
    }, ITERATIONS);

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Direct call:           " << t1 << " ns/call\n";
    std::cout << "Static call:           " << t2 << " ns/call\n";
    std::cout << "Dynamic call:          " << t3 << " ns/call\n";
    std::cout << "Dynamic typed call:    " << t4 << " ns/call\n";
}

void test_single_arg_call() {
    std::cout << "\n=== Test 2: Single-Argument Function (add(x)) ===" << std::endl;
    constexpr int ITERATIONS = 10'000'000;

    Calculator calc;
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<> dis(0.0, 100.0);

    // 预生成随机数，避免测量随机数生成时间
    std::vector<double> random_values;
    random_values.reserve(ITERATIONS);
    for (int i = 0; i < ITERATIONS; ++i) {
        random_values.push_back(dis(gen));
    }

    size_t idx = 0;
    auto setup = [&]() {
        calc = Calculator{};
        idx = 0;
    };

    // 1. 直接调用
    auto t1 = measure_best_ns(setup, [&]() {
        calc.add(random_values[idx++]);
        do_not_optimize(calc.value);
    }, ITERATIONS);

    // 2. 静态反射调用
    auto t2 = measure_best_ns(setup, [&]() {
        Reflection<Calculator>::static_call<"add">(calc, random_values[idx++]);
        do_not_optimize(calc.value);
    }, ITERATIONS);

    // 3. 动态反射调用
    auto t3 = measure_best_ns(setup, [&]() {
        auto result = Reflection<Calculator>::call(calc, "add", random_values[idx++]);
        do_not_optimize(result);
        do_not_optimize(calc.value);
    }, ITERATIONS);

    // 4. 动态反射调用（类型化快速路径）
    auto t4 = measure_best_ns(setup, [&]() {
        Reflection<Calculator>::call_typed<void>(calc, "add", random_values[idx++]);
        do_not_optimize(calc.value);
    }, ITERATIONS);

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Direct call:           " << t1 << " ns/call\n";
    std::cout << "Static call:           " << t2 << " ns/call\n";
    std::cout << "Dynamic call:          " << t3 << " ns/call\n";
    std::cout << "Dynamic typed call:    " << t4 << " ns/call\n";
    std::cout << "Dynamic overhead:      " << (t3 - t1) << " ns/call\n";
}

void test_multi_arg_call() {
    std::cout << "\n=== Test 3: Multi-Argument Function (compute(a,b,c)) ===" << std::endl;
    constexpr int ITERATIONS = 5'000'000;

    Calculator calc{ 100.0 };
    auto setup = [&]() { calc = Calculator{ 100.0 }; };

    // 1. 直接调用
    auto t1 = measure_best_ns(setup, [&]() {
        double result = calc.compute(1.0, 2.0, 3.0);
        do_not_optimize(result);
    }, ITERATIONS);

    // 2. 静态反射调用
    auto t2 = measure_best_ns(setup, [&]() {
        double result = Reflection<Calculator>::static_call<"compute">(calc, 1.0, 2.0, 3.0);
        do_not_optimize(result);
    }, ITERATIONS);

    // 3. 动态反射调用
    auto t3 = measure_best_ns(setup, [&]() {
        auto result = Reflection<Calculator>::call(calc, "compute", 1.0, 2.0, 3.0);
        do_not_optimize(result);
    }, ITERATIONS);

    // 4. 动态反射调用（类型化快速路径）
    auto t4 = measure_best_ns(setup, [&]() {
        double result = Reflection<Calculator>::call_typed<double>(calc, "compute", 1.0, 2.0, 3.0);
        do_not_optimize(result);
    }, ITERATIONS);

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Direct call:           " << t1 << " ns/call\n";
    std::cout << "Static call:           " << t2 << " ns/call\n";
    std::cout << "Dynamic call:          " << t3 << " ns/call\n";
    std::cout << "Dynamic typed call:    " << t4 << " ns/call\n";
}

void test_virtual_call() {
    std::cout << "\n=== Test 4: Virtual Function Call Overhead ===" << std::endl;
    constexpr int ITERATIONS = 10'000'000;

    AdvancedCalculator adv_calc;
    Calculator* base_ptr = &adv_calc;
    auto setup = [&]() { adv_calc.value = 0.0; };

    // 1. 直接虚调用
    auto t1 = measure_best_ns(setup, [&]() {
        double result = base_ptr->virtual_compute(5.0);
        do_not_optimize(result);
    }, ITERATIONS);

    // 2. 静态反射调用（通过基类）
    auto t2 = measure_best_ns(setup, [&]() {
        double result = Reflection<Calculator>::static_call<"virtual_compute">(*base_ptr, 5.0);
        do_not_optimize(result);
    }, ITERATIONS);

    // 3. 动态反射调用（通过基类）
    auto t3 = measure_best_ns(setup, [&]() {
        auto result = Reflection<Calculator>::call(*base_ptr, "virtual_compute", 5.0);
        do_not_optimize(result);
    }, ITERATIONS);

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Direct virtual call:   " << t1 << " ns/call\n";
    std::cout << "Static virtual call:   " << t2 << " ns/call\n";
    std::cout << "Dynamic virtual call:  " << t3 << " ns/call\n";
    std::cout << "Static minus direct:   " << (t2 - t1) << " ns\n";
    std::cout << "Dynamic minus direct:  " << (t3 - t1) << " ns\n";
}

void test_mixed_workload() {
    std::cout << "\n=== Test 5: Mixed Workload (Simulate Real Usage) ===" << std::endl;
    constexpr int ITERATIONS = 1'000'000;
    constexpr int CALC_COUNT = 1000;

    struct Operation {
        int index;
        double value;
        bool reset;
    };

    std::mt19937 gen(20260320);
    std::uniform_int_distribution<int> calc_dis(0, CALC_COUNT - 1);
    std::uniform_real_distribution<double> val_dis(0.0, 10.0);
    std::bernoulli_distribution reset_dis(0.2);

    std::vector<Operation> operations;
    operations.reserve(ITERATIONS);
    for (int i = 0; i < ITERATIONS; ++i) {
        operations.push_back({ calc_dis(gen), val_dis(gen), reset_dis(gen) });
    }

    std::vector<Calculator> calcs;
    calcs.reserve(CALC_COUNT);
    for (int i = 0; i < CALC_COUNT; ++i) {
        calcs.push_back(Calculator{ static_cast<double>(i) });
    }

    size_t op_index = 0;
    auto setup = [&]() {
        for (int i = 0; i < CALC_COUNT; ++i) {
            calcs[i].value = static_cast<double>(i);
        }
        op_index = 0;
    };

    // 场景1：全部直接调用（最优情况）
    auto t1 = measure_best_ns(setup, [&]() {
        const Operation& op = operations[op_index++];
        Calculator& calc = calcs[op.index];
        if (op.reset) calc.reset();
        else calc.add(op.value);
        do_not_optimize(calc.value);
    }, ITERATIONS);

    // 场景2：全部静态调用（编译期确定）
    auto t2 = measure_best_ns(setup, [&]() {
        const Operation& op = operations[op_index++];
        Calculator& calc = calcs[op.index];
        if (op.reset) Reflection<Calculator>::static_call<"reset">(calc);
        else Reflection<Calculator>::static_call<"add">(calc, op.value);
        do_not_optimize(calc.value);
    }, ITERATIONS);

    // 场景3：动态调用（配置驱动，如从文件读取函数名）
    auto t3 = measure_best_ns(setup, [&]() {
        const Operation& op = operations[op_index++];
        Calculator& calc = calcs[op.index];
        if (op.reset) {
            auto result = Reflection<Calculator>::call(calc, "reset");
            do_not_optimize(result);
        }
        else {
            auto result = Reflection<Calculator>::call(calc, "add", op.value);
            do_not_optimize(result);
        }
        do_not_optimize(calc.value);
    }, ITERATIONS);

    // 场景4：动态调用 + 类型化快速路径
    auto t4 = measure_best_ns(setup, [&]() {
        const Operation& op = operations[op_index++];
        Calculator& calc = calcs[op.index];
        if (op.reset) Reflection<Calculator>::call_typed<void>(calc, "reset");
        else Reflection<Calculator>::call_typed<void>(calc, "add", op.value);
        do_not_optimize(calc.value);
    }, ITERATIONS);

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Direct mixed:          " << t1 << " ns/op\n";
    std::cout << "Static mixed:          " << t2 << " ns/op\n";
    std::cout << "Dynamic mixed:         " << t3 << " ns/op\n";
    std::cout << "Dynamic typed mixed:   " << t4 << " ns/op\n";
    if (t1 > 0.0) {
        std::cout << "Dynamic / Direct:      " << (t3 / t1) << "x\n";
        std::cout << "DynamicTyped / Direct: " << (t4 / t1) << "x\n";
    }
}

void test_name_binding() {
    std::cout << "\n=== Test 6: Compile-Time vs Runtime Name Binding ===" << std::endl;
    constexpr int ITERATIONS = 5'000'000;

    Calculator calc;
    auto setup = [&]() { calc = Calculator{}; };

    // 1. 编译期名字（static_call）
    auto t1 = measure_best_ns(setup, [&]() {
        double result = Reflection<Calculator>::static_call<"compute">(calc, 1.0, 2.0, 3.0);
        do_not_optimize(result);
    }, ITERATIONS);

    // 2. 运行时 string 变量里的名字
    std::string func_name = "compute";
    auto t2 = measure_best_ns(setup, [&]() {
        auto result = Reflection<Calculator>::call(calc, func_name, 1.0, 2.0, 3.0);
        do_not_optimize(result);
    }, ITERATIONS);

    // 3. 字面量名字（编译器可能做常量折叠）
    auto t3 = measure_best_ns(setup, [&]() {
        auto result = Reflection<Calculator>::call(calc, "compute", 1.0, 2.0, 3.0);
        do_not_optimize(result);
    }, ITERATIONS);

    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Compile-time bound:    " << t1 << " ns/call\n";
    std::cout << "Runtime string var:    " << t2 << " ns/call\n";
    std::cout << "Runtime string literal:" << t3 << " ns/call\n";
}

// ============================================================================
// 主函数
// ============================================================================

int test_performance_main() {
    std::cout << "========================================" << std::endl;
    std::cout << "Reflection Performance Test Suite" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "Compiler: " << _MSC_VER << std::endl;
    std::cout << "Platform: " << (sizeof(void*) == 8 ? "x64" : "x86") << std::endl;
    std::cout << "Iterations: 5-10 million per test" << std::endl;
    std::cout << "Timing: best of 3 runs (Release build only)" << std::endl;

    // 预热，避免冷启动影响
    {
        Calculator calc;
        for (int i = 0; i < 100000; ++i) {
            calc.add(1.0);
            Reflection<Calculator>::static_call<"add">(calc, 1.0);
            Reflection<Calculator>::call(calc, "add", 1.0);
        }
        do_not_optimize(calc.value);
    }

    test_no_arg_call();
    test_single_arg_call();
    test_multi_arg_call();
    test_virtual_call();
    test_mixed_workload();
    test_name_binding();

    std::cout << "\n========================================" << std::endl;
    std::cout << "Performance Test Complete" << std::endl;
    std::cout << "========================================" << std::endl;

    return 0;
}
