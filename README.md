# reflect

一个 C++20 的基础反射与二进制序列化库（header-only）。

## 功能

- 编译期宏注册成员变量和成员函数：`REFLECT_FIELDS` / `REFLECT_METHODS`
- 调用：
  - `Reflection<T>::call<"name">(obj, ...)`
  - `Reflection<T>::call_as<Ret>(obj, "name", ...)`
  - `Reflection<T>::call(obj, "name", ...)`（返回 `std::any`）
- 只读元信息：`field_count_v<T>`、`method_count_v<T>`、`field_names_v<T>` / `method_names_v<T>`（静态数组）、`field_names<T>()` / `method_names<T>()`（返回 const 引用）、`for_each_field(obj, fn)`、`HasReflection<T>`
- 二进制序列化：算术类型、枚举、`std::string`、`std::vector`、`std::map`、`std::array`、`std::optional`、`std::variant`、`std::unique_ptr` / `std::shared_ptr` 以及 `REFLECT_FIELDS` 注册的类
- `deserialize_binary<T>` 接受 `std::span<const uint8_t>`（`std::vector` / 数组可直接传入）

## 用法

```cpp
#include <iostream>
#include "reflect/reflect.hpp"

namespace demo {
struct Person {
    std::string name;
    int age = 0;
    void birthday() { ++age; }
};
}

// 宏必须在全局作用域调用（不能放进 namespace 或类的作用域）
REFLECT_FIELDS(demo::Person, &demo::Person::name, &demo::Person::age);
REFLECT_METHODS(demo::Person, &demo::Person::birthday);

int main() {
    demo::Person p{ "wang", 20 };
    reflect::Reflection<demo::Person>::call(p, "birthday");
    reflect::Reflection<demo::Person>::call<"birthday">(p);

    for (auto name : reflect::field_names<demo::Person>()) {
        std::cout << name << '\n';
    }

    auto bytes = reflect::serialize_binary(p);
    auto p2 = reflect::deserialize_binary<demo::Person>(bytes);
}
```

## 构建

- 需要 Visual Studio 2022（v143）和 C++20。
- 源码为 UTF-8，项目已设置 `/utf-8`；复制到其它工程时请保留该选项。
- 测试使用不依赖 NDEBUG 的 `REFLECT_CHECK`，Release 下也会生效。
- 性能测试只在 Release（`/O2`）下有意义，结果取 3 次运行的最好成绩。

## 已知限制

- `REFLECT_FIELDS` / `REFLECT_METHODS` 必须在全局作用域调用。
- 名字从成员指针的字符串化结果中取最后一段，支持带命名空间的类型；不支持重载函数（`static_cast` 选重载会破坏名字）。
- 只有 `REFLECT_FIELDS` 注册的成员参与序列化；只注册 `REFLECT_METHODS` 的类型不可序列化（编译期会拒绝）。
- 反序列化要求目标类型可默认构造，包括容器元素、`std::variant` 的替代类型、`std::optional` 的 `T` 和智能指针的指向类型。
- 容器仅支持 `std::vector`、`std::map`、`std::array`；智能指针仅支持默认 deleter 的 `std::unique_ptr` / `std::shared_ptr`。
- 二进制格式使用本机字节序，没有 magic/version 字段；跨编译器或跨架构不保证兼容，改变 `REFLECT_FIELDS` 的成员顺序或数量也会使旧数据失效。
- 反序列化会检查越界长度和尾随字节，但没有总大小和嵌套深度上限，只应用于可信数据。
- `call` 通过 `std::any` 返回值，返回值必须可拷贝；不可拷贝的返回类型请用 `call_as`。
