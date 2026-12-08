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
  const std::string units = synthetic::WriteUnitDemo(argv[1]);
  if (!units.empty()) {
    std::cerr << units << '\n';
    return 1;
  }
  const std::string play = synthetic::WritePlayMap(argv[1]);
  if (!play.empty()) {
    std::cerr << play << '\n';
    return 1;
  }
  const std::string fight = synthetic::WriteFightFixtures(argv[1]);
  if (!fight.empty()) {
    std::cerr << fight << '\n';
    return 1;
  }
  const std::string campaign = synthetic::WriteCampaignFixtures(argv[1]);
  if (!campaign.empty()) {
    std::cerr << campaign << '\n';
    return 1;
  }
  std::cout << "fixtures: " << argv[1] << '\n';
  return 0;
}
