/* What every target of `atto deploy` shares: image digests, who tries a version,
 * and operation receipts. AttoActorDeployV1.h declares it. Included by
 * AttoActorDeployV1.c, and by AttoDeployRulesV1.c for a library without actor
 * cohorts, such as libtenantvm. */
#include <stdint.h>
#include <string.h>
#include <sys/random.h>
#include <unistd.h>

/* ---- SHA-256 (image identity) --------------------------------- */

typedef struct { uint32_t h[8]; uint64_t bytes; uint8_t buf[64]; size_t used; } Sha256;

static const uint32_t K256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha256_block(Sha256* s, const uint8_t* p) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
        w[i] = (uint32_t)p[4*i] << 24 | (uint32_t)p[4*i+1] << 16 | (uint32_t)p[4*i+2] << 8 | p[4*i+3];
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = ROR(w[i-15], 7) ^ ROR(w[i-15], 18) ^ (w[i-15] >> 3);
        uint32_t s1 = ROR(w[i-2], 17) ^ ROR(w[i-2], 19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a=s->h[0],b=s->h[1],c=s->h[2],d=s->h[3],e=s->h[4],f=s->h[5],g=s->h[6],h=s->h[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t t1 = h + (ROR(e,6) ^ ROR(e,11) ^ ROR(e,25)) + ((e & f) ^ (~e & g)) + K256[i] + w[i];
        uint32_t t2 = (ROR(a,2) ^ ROR(a,13) ^ ROR(a,22)) + ((a & b) ^ (a & c) ^ (b & c));
        h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    s->h[0]+=a; s->h[1]+=b; s->h[2]+=c; s->h[3]+=d; s->h[4]+=e; s->h[5]+=f; s->h[6]+=g; s->h[7]+=h;
}

static void sha256_init(Sha256* s) {
    static const uint32_t iv[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                                   0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(s->h, iv, sizeof iv); s->bytes = 0; s->used = 0;
}

static void sha256_update(Sha256* s, const uint8_t* p, size_t n) {
    s->bytes += n;
    while (n) {
        size_t take = 64 - s->used; if (take > n) take = n;
        memcpy(s->buf + s->used, p, take); s->used += take; p += take; n -= take;
        if (s->used == 64) { sha256_block(s, s->buf); s->used = 0; }
    }
}

static void sha256_final(Sha256* s, uint8_t out[32]) {
    const uint64_t bits = s->bytes * 8;
    const uint8_t one = 0x80, zero = 0;
    sha256_update(s, &one, 1);
    while (s->used != 56) sha256_update(s, &zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; ++i) len[i] = (uint8_t)(bits >> (56 - 8*i));
    sha256_update(s, len, 8);
    for (int i = 0; i < 8; ++i) {
        out[4*i] = (uint8_t)(s->h[i] >> 24); out[4*i+1] = (uint8_t)(s->h[i] >> 16);
        out[4*i+2] = (uint8_t)(s->h[i] >> 8); out[4*i+3] = (uint8_t)s->h[i];
    }
}

/* ---- routing ------------------------------------------------------------ */

uint64_t atto_deploy_text_key_v1(const char* text, size_t bytes) {
    uint8_t digest[32];
    uint64_t key = 0;
    Sha256 s;
    sha256_init(&s);
    if (bytes) sha256_update(&s, (const uint8_t*)text, bytes);
    sha256_final(&s, digest);
    for (int i = 0; i < 8; ++i) key = key << 8 | digest[i];
    return key;
}

uint32_t atto_deploy_bucket_v1(uint64_t salt, uint64_t key) {
    uint64_t z = (key ^ salt) + UINT64_C(0x9e3779b97f4a7c15);
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    z ^= z >> 31;
    return (uint32_t)(z % ATTO_DEPLOY_BPS_TOTAL);
}

static int64_t clamp_i64(uint64_t v) { return v > INT64_MAX ? INT64_MAX : (int64_t)v; }

/* ---- operation receipts ------------------------------------------------- */

/* Same rules as atto-common-source stdlib/core/deploy_receipt.atto. */
AttoReceiptAdmitV1 atto_receipt_admit_v1(int same_namespace, int64_t sequence, int64_t issued,
                                         int64_t high, int retained, int same_request) {
    if (!same_namespace) return ATTO_RECEIPT_UNKNOWN;
    if (sequence < 1 || sequence > issued) return ATTO_RECEIPT_INVALID;
    if (retained) return same_request ? ATTO_RECEIPT_REPLAY : ATTO_RECEIPT_CONFLICT;
    return sequence <= high ? ATTO_RECEIPT_EXPIRED : ATTO_RECEIPT_RUN;
}
int64_t atto_receipt_issue_v1(int64_t issued) { return issued < 0 || issued == INT64_MAX ? 0 : issued + 1; }
int64_t atto_receipt_slot_v1(int64_t sequence, int64_t capacity) {
    return sequence < 1 || capacity < 1 ? -1 : sequence % capacity;
}

/* Keep only what the kind uses, so ignored fields never cause a conflict. */
static int canonical_request(const AttoDeployRequestV1* in, AttoDeployRequestV1* out) {
    *out = (AttoDeployRequestV1){.kind = in->kind, .expected_epoch = in->expected_epoch};
    switch (in->kind) {
        case ATTO_DEPLOY_OP_STAGE:
            out->candidate = in->candidate;
            out->candidate_id = in->candidate_id;
            out->key_argument = in->key_argument;
            out->drain_policy = in->drain_policy;
            return 1;
        case ATTO_DEPLOY_OP_SET_TRAFFIC: out->candidate_bps = in->candidate_bps; return 1;
        case ATTO_DEPLOY_OP_PROMOTE:
        case ATTO_DEPLOY_OP_ABORT:
        case ATTO_DEPLOY_OP_CANARY_CONTINUE: return 1;
        case ATTO_DEPLOY_OP_CANARY_START:
            out->policy = in->policy;
            for (uint32_t i = in->policy.step_count; i < ATTO_CANARY_MAX_STEPS; ++i) out->policy.steps_bps[i] = 0;
            out->now = in->now;
            return 1;
        case ATTO_DEPLOY_OP_CANARY_CANCEL: out->expected_epoch = 0; return 1;
    }
    return 0;
}

/* Field by field: the structs have padding. */
static int same_request(const AttoDeployRequestV1* a, const AttoDeployRequestV1* b) {
    const AttoCanaryPolicyV1 *p = &a->policy, *q = &b->policy;
    return a->kind == b->kind && a->expected_epoch == b->expected_epoch
        && a->candidate == b->candidate && a->candidate_id == b->candidate_id && a->key_argument == b->key_argument
        && a->drain_policy == b->drain_policy
        && a->candidate_bps == b->candidate_bps && a->now == b->now
        && memcmp(p->steps_bps, q->steps_bps, sizeof p->steps_bps) == 0
        && p->step_count == q->step_count && p->min_samples == q->min_samples
        && p->max_ticks == q->max_ticks && p->max_failures == q->max_failures
        && p->healthy == q->healthy && p->context == q->context && p->held == q->held;
}

static AttoReceiptAdmitV1 look_up(const AttoDeployReceiptsV1* r, AttoDeployOperationIdV1 id,
                                  const AttoDeployRequestV1* request, int64_t* slot) {
    const int64_t sequence = clamp_i64(id.sequence);
    *slot = atto_receipt_slot_v1(sequence, ATTO_DEPLOY_RECEIPT_CAPACITY);
    const int retained = *slot >= 0 && r->kept[*slot].receipt.operation.sequence == id.sequence;
    return atto_receipt_admit_v1(id.namespace_id == r->namespace_id, sequence, r->issued, r->high, retained,
        retained && (!request || same_request(request, &r->kept[*slot].request)));
}

static AttoDeployStatusV1 refused(AttoReceiptAdmitV1 a) {
    return a == ATTO_RECEIPT_CONFLICT ? ATTO_DEPLOY_OPERATION_CONFLICT
         : a == ATTO_RECEIPT_EXPIRED ? ATTO_DEPLOY_RECEIPT_EXPIRED
         : a == ATTO_RECEIPT_UNKNOWN ? ATTO_DEPLOY_OUTCOME_UNKNOWN : ATTO_DEPLOY_INVALID_ARGUMENT;
}

AttoDeployStatusV1 atto_deploy_receipts_open_v1(AttoDeployReceiptsV1* r) {
    if (!r) return ATTO_DEPLOY_INVALID_ARGUMENT;
    memset(r, 0, sizeof *r);
    return getentropy(&r->namespace_id, sizeof r->namespace_id) == 0 && r->namespace_id
        ? ATTO_DEPLOY_OK : ATTO_DEPLOY_RESOURCE_LIMIT;
}

AttoDeployStatusV1 atto_deploy_receipts_issue_v1(AttoDeployReceiptsV1* r, AttoDeployOperationIdV1* out) {
    if (!r || !out) return ATTO_DEPLOY_INVALID_ARGUMENT;
    const int64_t next = atto_receipt_issue_v1(r->issued);
    if (next) r->issued = next;
    *out = (AttoDeployOperationIdV1){r->namespace_id, (uint64_t)next};
    return next ? ATTO_DEPLOY_OK : ATTO_DEPLOY_RESOURCE_LIMIT;
}

AttoDeployStatusV1 atto_deploy_receipts_submit_v1(
        AttoDeployReceiptsV1* r, AttoDeployOperationIdV1 id, const AttoDeployRequestV1* request,
        AttoDeployRunV1 run, void* target, AttoDeployOperationReceiptV1* out) {
    AttoDeployOperationReceiptV1 receipt = {0};
    AttoDeployRequestV1 wanted;
    if (out) *out = receipt;
    if (!r || !run || !request || !canonical_request(request, &wanted)) return ATTO_DEPLOY_INVALID_ARGUMENT;
    int64_t slot;
    const AttoReceiptAdmitV1 admit = look_up(r, id, &wanted, &slot);
    AttoDeployStatusV1 st;
    if (admit == ATTO_RECEIPT_RUN) {
        receipt.operation = id;
        receipt.kind = wanted.kind;
        st = receipt.status = run(target, &wanted, &receipt.routing);
        r->high = (int64_t)id.sequence;
        r->kept[slot].request = wanted;
        r->kept[slot].receipt = receipt;
    } else if (admit == ATTO_RECEIPT_REPLAY) {
        receipt = r->kept[slot].receipt;
        receipt.replayed = 1;
        st = receipt.status;
    } else {
        st = refused(admit);
    }
    if (out) *out = receipt;
    return st;
}

AttoDeployStatusV1 atto_deploy_receipts_status_v1(
        const AttoDeployReceiptsV1* r, AttoDeployOperationIdV1 id, AttoDeployOperationReceiptV1* out) {
    if (!r || !out) return ATTO_DEPLOY_INVALID_ARGUMENT;
    memset(out, 0, sizeof *out);
    int64_t slot;
    const AttoReceiptAdmitV1 admit = look_up(r, id, NULL, &slot);
    if (admit != ATTO_RECEIPT_REPLAY) return admit == ATTO_RECEIPT_RUN ? ATTO_DEPLOY_OUTCOME_UNKNOWN : refused(admit);
    *out = r->kept[slot].receipt;
    out->replayed = 1;
    return ATTO_DEPLOY_OK;
}
