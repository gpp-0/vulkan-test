#pragma once
#include <cstring>
#include <string>
#include <vector>

struct CStrCompare {
  bool operator()(const char *a, const char *b) const {
    return strcmp(a, b) < 0;
  }
};

std::vector<char> readFile(const std::string &filename);