#pragma once

/**
 * @file reflect.hpp
 * @brief 现代C++反射序列化库 - 支持成员变量和成员函数反射
 * @version C++20
 */

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <optional>
#include <variant>
#include <tuple>
#include <any>
#include <type_traits>
#include <fstream>
#include <array>
#include <memory>
#include <string_view>
#include <utility>
#include <typeinfo>
#include <filesystem>
#include <stdexcept>
#include <concepts>
#include <span>
#include <limits>

namespace reflect {

	// ============================================================================
	// 第一部分：编译期字符串处理
	// ============================================================================

	namespace detail {

		consteval std::string_view trim(std::string_view sv) {
			while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1);
			while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t')) sv.remove_suffix(1);
			return sv;
		}

		consteval std::string_view extract_name(std::string_view sv) {
			sv = trim(sv);
			size_t pos = sv.rfind("::");
			if (pos != std::string_view::npos) {
				pos += 2;
				return trim(sv.substr(pos));
			}
			return sv;
		}

		template<size_t N>
		consteval auto split_names(std::string_view str) {
			std::array<std::string_view, N> result{};
			size_t idx = 0, start = 0;
			for (size_t i = 0; i <= str.size(); ++i) {
				if (i == str.size() || str[i] == ',') {
					result[idx++] = extract_name(str.substr(start, i - start));
					start = i + 1;
					while (start < str.size() && str[start] == ' ') ++start;
				}
			}
			return result;
		}

	}	// namespace detail


	// ============================================================================
	// 第二部分：反射宏系统
	// ============================================================================

	namespace detail {

		// 成员变量
		template<typename T> struct field_count : std::integral_constant<size_t, 0> {};
		template<typename T> constexpr auto field_names() { return std::array<std::string_view, 0>{}; }
		template<typename T> constexpr auto field_ptrs() { return std::tuple<>(); }

		// 成员函数
		template<typename T> struct method_count : std::integral_constant<size_t, 0> {};
		template<typename T> constexpr auto method_names() { return std::array<std::string_view, 0>{}; }
		template<typename T> constexpr auto method_ptrs() { return std::tuple<>(); }

		// 序列化只读写 REFLECT_FIELDS 注册的成员；只注册函数的类型不能当作可序列化。
		template<typename T> concept Serializable = field_count<T>::value > 0;

		template<typename... Args>
		consteval size_t count_args(Args...) { return sizeof...(Args); }

	}	// namespace detail

	// 反射成员变量
#define REFLECT_FIELDS(Type, ...) \
		template<> struct reflect::detail::field_count<Type> \
			: std::integral_constant<size_t, reflect::detail::count_args(__VA_ARGS__)> {}; \
		template<> inline constexpr auto reflect::detail::field_names<Type>() { \
			return reflect::detail::split_names<reflect::detail::count_args(__VA_ARGS__)>(#__VA_ARGS__); \
		} \
		template<> inline constexpr auto reflect::detail::field_ptrs<Type>() { \
			return std::make_tuple(__VA_ARGS__); \
		}


	// 反射成员函数
#define REFLECT_METHODS(Type, ...) \
		template<> struct reflect::detail::method_count<Type> \
			: std::integral_constant<size_t, reflect::detail::count_args(__VA_ARGS__)> { \
			static_assert(detail::method_count<Type>::value <= 50, "Too many methods, consider using iterative approach"); \
		}; \
		template<> inline constexpr auto reflect::detail::method_names<Type>() { \
			return reflect::detail::split_names<reflect::detail::count_args(__VA_ARGS__)>(#__VA_ARGS__); \
		} \
		template<> inline constexpr auto reflect::detail::method_ptrs<Type>() { \
			return std::make_tuple(__VA_ARGS__); \
		}

	// 公共只读元信息
	template<typename T>
	concept HasReflection = detail::field_count<T>::value > 0 || detail::method_count<T>::value > 0;

	template<typename T>
	inline constexpr size_t field_count_v = detail::field_count<T>::value;

	template<typename T>
	inline constexpr size_t method_count_v = detail::method_count<T>::value;

	template<typename T>
	inline constexpr auto field_names_v = detail::field_names<T>();

	template<typename T>
	inline constexpr auto method_names_v = detail::method_names<T>();

	template<typename T>
	constexpr const auto& field_names() { return field_names_v<T>; }

	template<typename T>
	constexpr const auto& method_names() { return method_names_v<T>; }

	// 依次回调 (field_name, field_value&)；field_value 保留对象的 const 属性
	template<typename T, typename F>
	constexpr void for_each_field(T&& obj, F&& fn) {
		using U = std::remove_cvref_t<T>;
		constexpr const auto& names = field_names_v<U>;
		constexpr auto ptrs = detail::field_ptrs<U>();
		[&]<size_t... Is>(std::index_sequence<Is...>) {
			(fn(names[Is], std::forward<T>(obj).*std::get<Is>(ptrs)), ...);
		}(std::make_index_sequence<detail::field_count<U>::value>{});
	}


	// ============================================================================
	// 第三部分：反射系统（动静态反射调用，运行时字符串调用）
	// ============================================================================

	namespace detail {

		template<size_t N>
		struct FixedString {
			char data[N]{};

			consteval FixedString(const char(&str)[N]) {
				for (size_t i = 0; i < N; ++i) data[i] = str[i];
			}

			constexpr std::string_view sv() const { return { data, N - 1 }; }
		};

		template<typename Class>
		[[noreturn]] inline void throw_method_not_found(std::string_view name) {
			throw std::runtime_error("Method '" + std::string(name) + "' not found in " + typeid(Class).name());
		}

		[[noreturn]] inline void throw_argument_mismatch(std::string_view name) {
			throw std::runtime_error("Method parameter mismatch or const qualifier error: <" + std::string(name) + ">");
		}

	}	// namespace detail


	// 反射调用接口
	template<typename Class>
	class Reflection {
	public:
		// 运行时名字调用，返回 std::any
		template<typename Object, typename... Args>
		static std::any call(Object&& obj, std::string_view name, Args&&... args) {
			constexpr size_t N = detail::method_count<Class>::value;
			return call_impl<0, N>(get_ptr(std::forward<Object>(obj)), name, std::forward<Args>(args)...);
		}

		// 运行时名字调用，返回 Ret（避免 std::any）
		template<typename Ret, typename Object, typename... Args>
		static Ret call_as(Object&& obj, std::string_view name, Args&&... args) {
			constexpr size_t N = detail::method_count<Class>::value;
			auto obj_ptr = get_ptr(std::forward<Object>(obj));
			return call_as_impl<0, N, decltype(obj_ptr), Ret, Args...>(obj_ptr, name, std::forward<Args>(args)...);
		}

		// 编译期名字调用；名字不存在会在编译期报错
		template<detail::FixedString Name, typename Object, typename... Args>
		static decltype(auto) call(Object&& obj, Args&&... args) {
			constexpr size_t idx = find_index<Name>();
			static_assert(idx != static_cast<size_t>(-1), "Method not found");

			constexpr auto func = std::get<idx>(detail::method_ptrs<Class>());
			return (get_ptr(std::forward<Object>(obj))->*func)(std::forward<Args>(args)...);
		}

	private:
		static Class* get_ptr(Class* p) { return p; }
		static Class* get_ptr(Class& r) { return &r; }
		static const Class* get_ptr(const Class* p) { return p; }
		static const Class* get_ptr(const Class& r) { return &r; }

		static Class* get_ptr(Class&& r) = delete;
		static const Class* get_ptr(const Class&& r) = delete;

		template<detail::FixedString Name>
		static consteval size_t find_index() {
			constexpr const auto& names = method_names_v<Class>;
			for (size_t i = 0; i < names.size(); ++i)
				if (names[i] == Name.sv()) return i;
			return static_cast<size_t>(-1);
		}

		// 运行期名字递归比较；小方法集保持这条快路径，避免常数级额外查找开销
		template<size_t I, size_t N, typename ObjPtr, typename... Args>
		static std::any call_impl(ObjPtr obj, std::string_view name, Args&&... args) {
			constexpr const auto& names = method_names_v<Class>;

			if constexpr (I < N) {
				if (names[I] == name) {
					constexpr auto func = std::get<I>(detail::method_ptrs<Class>());

					if constexpr (requires { (obj->*func)(std::forward<Args>(args)...); }) {
						using result_t = std::invoke_result_t<decltype(func), ObjPtr, Args...>;
						if constexpr (std::is_void_v<result_t>) {
							(obj->*func)(std::forward<Args>(args)...);
							return std::any{};
						}
						else {
							return std::any{ (obj->*func)(std::forward<Args>(args)...) };
						}
					}
					else {
						detail::throw_argument_mismatch(name);
					}
				}
				return call_impl<I + 1, N>(obj, name, std::forward<Args>(args)...);
			}
			detail::throw_method_not_found<Class>(name);
		}

		template<size_t I, size_t N, typename ObjPtr, typename Ret, typename... Args>
		static Ret call_as_impl(ObjPtr obj, std::string_view name, Args&&... args) {
			constexpr const auto& names = method_names_v<Class>;

			if constexpr (I < N) {
				if (names[I] == name) {
					constexpr auto func = std::get<I>(detail::method_ptrs<Class>());

					if constexpr (std::is_invocable_r_v<Ret, decltype(func), ObjPtr, Args...>) {
						if constexpr (std::is_void_v<Ret>) {
							(obj->*func)(std::forward<Args>(args)...);
							return;
						}
						else {
							return (obj->*func)(std::forward<Args>(args)...);
						}
					}
					else {
						detail::throw_argument_mismatch(name);
					}
				}
				return call_as_impl<I + 1, N, ObjPtr, Ret, Args...>(obj, name, std::forward<Args>(args)...);
			}
			detail::throw_method_not_found<Class>(name);
		}
	};

	// ============================================================================
	// 第四部分：类型特征（用于序列化）
	// ============================================================================

	namespace detail {

		template<typename T> struct is_length_prefixed_container : std::false_type {};
		template<typename T, typename Alloc> struct is_length_prefixed_container<std::vector<T, Alloc>> : std::true_type {};
		template<typename K, typename V, typename Comp, typename Alloc> struct is_length_prefixed_container<std::map<K, V, Comp, Alloc>> : std::true_type {};
		template<typename T> inline constexpr bool is_length_prefixed_container_v = is_length_prefixed_container<T>::value;

		template<typename T> struct is_std_array : std::false_type {};
		template<typename T, size_t N> struct is_std_array<std::array<T, N>> : std::true_type {};
		template<typename T> inline constexpr bool is_std_array_v = is_std_array<T>::value;

		template<typename T> struct is_optional : std::false_type {};
		template<typename T> struct is_optional<std::optional<T>> : std::true_type {};
		template<typename T> inline constexpr bool is_optional_v = is_optional<T>::value;

		template<typename T> struct is_serializable_smart_ptr : std::false_type {};
		template<typename T> struct is_serializable_smart_ptr<std::unique_ptr<T>> : std::true_type {};
		template<typename T> struct is_serializable_smart_ptr<std::shared_ptr<T>> : std::true_type {};
		template<typename T> inline constexpr bool is_serializable_smart_ptr_v = is_serializable_smart_ptr<T>::value;

	}	// namespace detail


	// ============================================================================
	// 第五部分：二进制序列化器
	// ============================================================================

	class BinarySerializer {
	public:
		std::vector<uint8_t> data;

		template<typename T>
			requires std::is_arithmetic_v<T> || std::is_enum_v<T>
		void write(const T & value) {
			const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&value);
			data.insert(data.end(), bytes, bytes + sizeof(T));
		}

		void write(const std::string& str) {
			if (str.size() > (std::numeric_limits<uint32_t>::max)()) {
				throw std::length_error("String too long to serialize");
			}
			write(static_cast<uint32_t>(str.size()));
			data.insert(data.end(), str.begin(), str.end());
		}

		template<typename T>
			requires detail::is_length_prefixed_container_v<T> || detail::is_std_array_v<T>
		void write(const T & container) {
			if constexpr (detail::is_std_array_v<T>) {
				for (const auto& item : container) write(item);
			}
			else {
				if (container.size() > (std::numeric_limits<uint32_t>::max)()) {
					throw std::length_error("Container too large to serialize");
				}
				write(static_cast<uint32_t>(container.size()));
				for (const auto& item : container) {
					if constexpr (requires { typename T::mapped_type; }) {
						write(item.first);
						write(item.second);
					}
					else {
						write(item);
					}
				}
			}
		}

		template<typename T>
			requires detail::is_optional_v<T>
		void write(const T& opt) {
			write(static_cast<bool>(opt.has_value()));
			if (opt.has_value()) write(*opt);
		}

		template<typename... Args>
		void write(const std::variant<Args...>& var) {
			write(static_cast<uint32_t>(var.index()));
			std::visit([this](const auto& val) { this->write(val); }, var);
		}

		template<typename T>
			requires detail::is_serializable_smart_ptr_v<T>
		void write(const T& ptr) {
			write(static_cast<bool>(ptr != nullptr));
			if (ptr) write(*ptr);
		}

		template<typename T>
			requires detail::Serializable<T>
		void write(const T& obj) {
			write_fields(obj, std::make_index_sequence<detail::field_count<T>::value>{});
		}

	private:
		template<typename T, size_t... Is>
		void write_fields(const T& obj, std::index_sequence<Is...>) {
			constexpr auto ptrs = detail::field_ptrs<T>();
			(write(obj.*std::get<Is>(ptrs)), ...);
		}
	};

	// ============================================================================
	// 第六部分：二进制反序列化器
	// ============================================================================

	class BinaryDeserializer {
	public:
		const uint8_t* data;
		size_t size;
		size_t pos = 0;

		BinaryDeserializer(std::span<const uint8_t> d) : data(d.data()), size(d.size()) {}

		size_t remaining() const noexcept { return size - pos; }
		bool at_end() const noexcept { return pos == size; }

		template<typename T>
			requires std::is_arithmetic_v<T> || std::is_enum_v<T>
		void read(T & value) {
			if (sizeof(T) > remaining()) throw std::runtime_error("Buffer overflow");
			std::memcpy(&value, data + pos, sizeof(T));
			pos += sizeof(T);
		}

		void read(std::string& str) {
			uint32_t len;
			read(len);
			if (len > remaining()) throw std::runtime_error("String overflow");
			str.assign(reinterpret_cast<const char*>(data + pos), len);
			pos += len;
		}

		template<typename T>
			requires detail::is_length_prefixed_container_v<T> || detail::is_std_array_v<T>
		void read(T & container) {
			if constexpr (detail::is_std_array_v<T>) {
				for (auto& item : container) read(item);
			}
			else {
				uint32_t len;
				read(len);
				container.clear();
				if constexpr (requires { container.reserve(0); }) {
					// 不按输入长度直接大额预分配，避免坏数据瞬时占用大量内存
					constexpr size_t max_reserve = 1 << 20;
					container.reserve(len < max_reserve ? static_cast<size_t>(len) : max_reserve);
				}
				for (uint32_t i = 0; i < len; ++i) {
					if constexpr (requires { typename T::mapped_type; }) {
						typename T::key_type key;
						typename T::mapped_type val;
						read(key);
						read(val);
						container.emplace(std::move(key), std::move(val));
					}
					else {
						typename T::value_type val;
						read(val);
						container.push_back(std::move(val));
					}
				}
			}
		}

		template<typename T>
			requires detail::is_optional_v<T>
		void read(T& opt) {
			bool has_val;
			read(has_val);
			if (has_val) {
				typename T::value_type val;
				read(val);
				opt.emplace(std::move(val));
			}
			else {
				opt = std::nullopt;
			}
		}

		template<typename... Args>
		void read(std::variant<Args...>& var) {
			uint32_t index;
			read(index);

			if (index >= sizeof...(Args)) {
				throw std::runtime_error("Invalid variant index");
			}

			read_variant_impl<0, Args...>(var, index);
		}

		template<typename T>
			requires detail::is_serializable_smart_ptr_v<T>
		void read(T& ptr) {
			bool has_val;
			read(has_val);
			if (has_val) {
				using Pointee = typename T::element_type;
				auto val = std::make_unique<Pointee>();
				read(*val);
				if constexpr (std::is_same_v<T, std::unique_ptr<Pointee>>) {
					ptr = std::move(val);
				}
				else {
					ptr = std::shared_ptr<Pointee>(std::move(val));
				}
			}
			else {
				ptr = nullptr;
			}
		}

		template<typename T>
			requires detail::Serializable<T>
		void read(T& obj) {
			read_fields(obj, std::make_index_sequence<detail::field_count<T>::value>{});
		}

	private:
		template<size_t I, typename... Args>
		void read_variant_impl(std::variant<Args...>& var, uint32_t target) {
			if constexpr (I < sizeof...(Args)) {
				if (target == I) {
					using Type = std::variant_alternative_t<I, std::variant<Args...>>;
					static_assert(std::is_default_constructible_v<Type>,
						"variant alternative must be default constructible for deserialization");
					Type val;
					read(val);
					var.template emplace<I>(std::move(val));
				}
				else {
					read_variant_impl<I + 1, Args...>(var, target);
				}
			}
		}

		template<typename T, size_t... Is>
		void read_fields(T& obj, std::index_sequence<Is...>) {
			constexpr auto ptrs = detail::field_ptrs<T>();
			((this->read(obj.*std::get<Is>(ptrs))), ...);
		}
	};


	// ============================================================================
	// 第七部分：便捷API
	// ============================================================================

	template<typename T>
	std::vector<uint8_t> serialize_binary(const T& obj) {
		BinarySerializer ser;
		ser.write(obj);
		return std::move(ser.data);
	}

	template<typename T>
	T deserialize_binary(std::span<const uint8_t> data) {
		T obj{};
		BinaryDeserializer des(data);
		des.read(obj);
		if (!des.at_end()) throw std::runtime_error("Trailing bytes after deserialization");
		return obj;
	}

	template<typename T>
	void serialize_to_file(const T& obj, std::string_view file_path) {
		BinarySerializer ser;
		ser.write(obj);
		std::ofstream file(std::string(file_path), std::ios::binary);
		if (!file) throw std::runtime_error("Failed to open file for writing: " + std::string(file_path));
		file.write(reinterpret_cast<const char*>(ser.data.data()), ser.data.size());
		if (!file) throw std::runtime_error("Failed to write file: " + std::string(file_path));
	}

	template<typename T>
	T deserialize_from_file(std::string_view file_path) {
		if (!std::filesystem::exists(file_path)) {
			throw std::runtime_error("File not found: " + std::string(file_path));
		}
		std::vector<uint8_t> data;
		size_t file_size = std::filesystem::file_size(file_path);
		data.resize(file_size);
		std::basic_ifstream<uint8_t, std::char_traits<uint8_t>> file(std::string(file_path), std::ios::binary);
		if (!file) throw std::runtime_error("Failed to open file for reading: " + std::string(file_path));
		file.read(data.data(), data.size());
		if (!file) throw std::runtime_error("Failed to read file: " + std::string(file_path));
		T obj{};
		BinaryDeserializer des(data);
		des.read(obj);
		if (!des.at_end()) throw std::runtime_error("Trailing bytes after deserialization");
		return obj;
	}

} // namespace reflect
