// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof that work forms are rows: the shipped ones, a choice with nothing behind it, no table
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_work_test.cpp -- uidef::work::read over the boat company's table
// of forms. Draws nothing and starts nothing: orf_app_test.py does the steps.
#include "uidef_work.hpp"

#include <cstdio>
#include <string>

namespace {

int g_fail = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

} // namespace

int main() {
    const auto any = [](const std::string&) { return true; };
    const auto good = uidef::work::read(ORF_WORK_DBF, any);
    check(good.error.empty() && good.problems.empty() && good.all.size() == 18, "the shipped table has 18 forms " + good.error);
    const auto order = good.all.find("NEWORDER");
    check(order != good.all.end() && order->second.title == "New order" && !order->second.button.empty() && !order->second.fields.empty() &&
          order->second.fields[0].name == "CUSTOMER" && order->second.fields[0].kind == "choice" && order->second.fields[0].needed,
          "a form has its title, its button and its boxes in order");
    check(uidef::work::refuse(good, "neworder").empty() && uidef::work::refuse(good, "BURN").find("no work form \"BURN\"") != std::string::npos,
          "a target is found by name, in any case, or said to be missing");
    const auto blind = uidef::work::read(ORF_WORK_DBF, [](const std::string& v) { return v != "C_CUSTOMERS"; });
    check(blind.problems.size() == 1 && blind.problems[0].find("no View C_CUSTOMERS") != std::string::npos, "a choice whose View is not there is named");
    check(uidef::work::read("NOPE.dbf", any).error.find("There is no table of work forms") == 0, "a missing table is said");
    std::printf("%s\n", g_fail ? "uidef_work_test: FAIL" : "uidef_work_test: PASS");
    return g_fail ? 1 : 0;
}
