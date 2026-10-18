#include <signal.h>

#include "signals.h"
#include "test.h"

TEST(signals_parse_names_in_every_spelling) {
    CHECK_INT(signal_from_name("INT"), SIGINT);
    CHECK_INT(signal_from_name("SIGINT"), SIGINT);
    CHECK_INT(signal_from_name("sigterm"), SIGTERM);
    CHECK_INT(signal_from_name("kill"), SIGKILL);
    CHECK_INT(signal_from_name("9"), 9);
    CHECK_INT(signal_from_name("0"), 0);
}

TEST(signals_reject_unknown_input) {
    CHECK_INT(signal_from_name("NOPE"), -1);
    CHECK_INT(signal_from_name(""), -1);
    CHECK_INT(signal_from_name("999"), -1);
    CHECK_INT(signal_from_name("-1"), -1);
    CHECK_INT(signal_from_name("SIG"), -1);
}

TEST(signals_name_numbers_back) {
    CHECK_STR(signal_name(SIGHUP), "HUP");
    CHECK_STR(signal_name(SIGTSTP), "TSTP");
    CHECK(signal_name(0) == NULL);
    CHECK(signal_name(63) == NULL);
}

TEST(signals_table_round_trips) {
    for (int n = 1; n < signal_count(); n++) {
        const char *name = signal_name(n);
        if (!name) continue;
        CHECK_INT(signal_from_name(name), n);
    }
}
