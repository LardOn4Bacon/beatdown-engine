#include "synthetic.hpp"

#include <iostream>

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "usage: gen_fixtures DIR\n";
    return 2;
  }
  const std::string error = synthetic::WriteSampleTree(argv[1]);
  if (!error.empty()) {
    std::cerr << error << '\n';
    return 1;
  }
  std::cout << "fixtures: " << argv[1] << '\n';
  return 0;
}
