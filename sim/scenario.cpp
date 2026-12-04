// SPDX-License-Identifier: Apache-2.0
#include "scenario.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace sg::sim {
namespace {

std::string trim(const std::string& s) {
  const auto b = s.find_first_not_of(" \t\r");
  if (b == std::string::npos) return "";
  const auto e = s.find_last_not_of(" \t\r");
  return s.substr(b, e - b + 1);
}

bool parse_double(const std::string& s, double& out) {
  char* end = nullptr;
  out = std::strtod(s.c_str(), &end);
  return end && *end == '\0' && !s.empty();
}

const char* kActions[] = {"set",  "ramp", "forecast", "fault", "clear",  "estop", "expect",
                          "note", "demand", "arm",    "disarm", "drive", "manual"};

}  // namespace

std::optional<Scenario> parse_scenario(const std::string& text, ParseError& err) {
  Scenario sc;
  std::istringstream in(text);
  std::string raw;
  int lineno = 0;
  while (std::getline(in, raw)) {
    ++lineno;
    const auto hash = raw.find('#');
    std::string line = trim(hash == std::string::npos ? raw : raw.substr(0, hash));
    if (line.empty()) continue;

    // Header keys: "name: ...", "seed: 42", "duration: 300", "description: ..."
    const auto colon = line.find(':');
    if (colon != std::string::npos && line.find('=') == std::string::npos &&
        !std::isdigit(static_cast<unsigned char>(line[0]))) {
      const std::string key = trim(line.substr(0, colon));
      const std::string val = trim(line.substr(colon + 1));
      double d = 0;
      if (key == "name") sc.name = val;
      else if (key == "description") sc.description = val;
      else if (key == "seed" && parse_double(val, d)) sc.seed = static_cast<std::uint64_t>(d);
      else if (key == "duration" && parse_double(val, d) && d > 0) sc.duration = d;
      else if (key == "profile" && (val == "bench" || val == "vehicle")) sc.profile = val;
      else {
        err = {lineno, "unknown or invalid header '" + key + "'"};
        return std::nullopt;
      }
      continue;
    }

    std::istringstream ls(line);
    std::string tok;
    ScenarioStep st;
    st.line = lineno;
    if (!(ls >> tok) || !parse_double(tok, st.t) || st.t < 0) {
      err = {lineno, "expected a time in seconds"};
      return std::nullopt;
    }
    if (!(ls >> st.action)) {
      err = {lineno, "expected an action"};
      return std::nullopt;
    }
    if (std::find(std::begin(kActions), std::end(kActions), st.action) == std::end(kActions)) {
      err = {lineno, "unknown action '" + st.action + "'"};
      return std::nullopt;
    }
    if (st.action == "note") {
      std::string rest;
      std::getline(ls, rest);
      st.positional = trim(rest);
      sc.steps.push_back(st);
      continue;
    }
    while (ls >> tok) {
      const auto eq = tok.find('=');
      // expect uses comparison operators: key=value, key>=value, key<=value
      if (st.action == "expect") {
        const auto ge = tok.find(">=");
        const auto le = tok.find("<=");
        if (ge != std::string::npos) { st.args[tok.substr(0, ge) + ">="] = tok.substr(ge + 2); continue; }
        if (le != std::string::npos) { st.args[tok.substr(0, le) + "<="] = tok.substr(le + 2); continue; }
      }
      if (eq == std::string::npos) {
        if (!st.positional.empty()) {
          err = {lineno, "unexpected token '" + tok + "'"};
          return std::nullopt;
        }
        st.positional = tok;
      } else {
        st.args[tok.substr(0, eq)] = tok.substr(eq + 1);
      }
    }
    if ((st.action == "fault" || st.action == "clear") && st.positional.empty()) {
      err = {lineno, st.action + " needs a target (e.g. surface_ir, link)"};
      return std::nullopt;
    }
    if (st.action == "estop" && st.positional != "on" && st.positional != "off") {
      err = {lineno, "estop needs on|off"};
      return std::nullopt;
    }
    if (st.action == "drive" && st.positional != "stopped" && st.positional != "manual" &&
        st.positional != "auto") {
      err = {lineno, "drive needs stopped|manual|auto"};
      return std::nullopt;
    }
    if (st.action == "ramp" && st.args.find("over") == st.args.end()) {
      err = {lineno, "ramp needs over=<seconds>"};
      return std::nullopt;
    }
    sc.steps.push_back(std::move(st));
  }
  std::stable_sort(sc.steps.begin(), sc.steps.end(),
                   [](const ScenarioStep& a, const ScenarioStep& b) { return a.t < b.t; });
  return sc;
}

std::optional<Scenario> load_scenario(const std::string& path, ParseError& err) {
  std::ifstream f(path);
  if (!f) {
    err = {0, "cannot open " + path};
    return std::nullopt;
  }
  std::stringstream ss;
  ss << f.rdbuf();
  return parse_scenario(ss.str(), err);
}

}  // namespace sg::sim
