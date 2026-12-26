#include "test_framework.hpp"

#include <iostream>
#include <vector>

namespace test_framework {
namespace {

struct TestEntry {
  const char* name;
  TestFunction function;
};

std::vector<TestEntry>& registry() {
  static std::vector<TestEntry> entries;
  return entries;
}

}  // namespace

void register_test(const char* name, TestFunction fn) {
  registry().push_back(TestEntry{name, fn});
}

int run_all_tests() {
  int passed = 0;
  int failed = 0;
  std::vector<std::string> failures;

  for (const TestEntry& test : registry()) {
    try {
      test.function();
      ++passed;
      std::cout << "[PASS] " << test.name << '\n';
    } catch (const TestFailure& failure) {
      ++failed;
      std::cout << "[FAIL] " << test.name << "\n  " << failure.what() << '\n';
      failures.push_back(std::string(test.name) + "\n  " + failure.what());
    } catch (const std::exception& error) {
      ++failed;
      std::cout << "[FAIL] " << test.name << "\n  unexpected exception: " << error.what()
                << '\n';
      failures.push_back(std::string(test.name) + "\n  unexpected exception: " + error.what());
    } catch (...) {
      ++failed;
      std::cout << "[FAIL] " << test.name << "\n  unexpected unknown exception\n";
      failures.push_back(std::string(test.name) + "\n  unexpected unknown exception");
    }
  }

  std::cout << '\n' << passed << " passed, " << failed << " failed, " << (passed + failed)
            << " total\n";
  if (!failures.empty()) {
    std::cout << "\nFAILURE DETAILS:\n";
    for (const std::string& failure : failures) {
      std::cout << failure << '\n';
    }
  }
  return failed == 0 ? 0 : 1;
}

}  // namespace test_framework
