#pragma once
enum { KIND_TALLY, KIND_TOGETHER, KIND_MAIN };
/* KIND_TALLY. A message is three numbers: what to do, a, b. */
enum { TALLY_ADD /* a, and b is the version that sends it */, TALLY_READ, TALLY_SEND_ADD /* to actor a, b times 1 */, TALLY_SPIN,
       TALLY_ADD_THEN_TRAP, TALLY_SPAWN /* kind a */ };
/* Every reply of any kind is one of these. */
typedef struct {
    long long version;   /* of the code that answers */
    long long total;
    long long starts;    /* times its starting hook ran */
    long long by_new;    /* messages that version 2 or later handled */
    long long from_newer;/* messages sent by newer code than handled them, which must never happen */
    long long dirty;     /* times its memory was not empty when it began */
    long long said;      /* what the last host call returned */
} Tally;
