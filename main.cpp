#include <iostream>
#include "reflect/reflect.hpp"
#include "tests/test.h"




int main() {
	const int reflection_result = test_reflection_main();
	const int performance_result = test_performance_main();

	return (reflection_result != 0 || performance_result != 0) ? 1 : 0;
}
