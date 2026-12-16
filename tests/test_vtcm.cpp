// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the DSP's allocation policy with a resource manager that can offer
// more bytes across several pages than it can provide on one page.
#include <assert.h>
#include <malloc.h>
#include "tf_power.cpp"

static constexpr unsigned MB = 1u << 20;
static unsigned total, avail, page, requested, calls, releases;
static bool single_page, null_ptr;
static unsigned char memory;

extern "C" {
unsigned long long qurt_sysclock_get_hw_ticks() { return 0; }
int compute_resource_query_VTCM(unsigned, unsigned* size, void*, unsigned* free_bytes, void*) {
  *size = total;
  *free_bytes = avail;
  return total ? 0 : -1;
}
int compute_resource_attr_init(compute_res_attr_t*) { return 0; }
int compute_resource_attr_set_vtcm_param(compute_res_attr_t*, unsigned size, unsigned char single) {
  requested = size;
  single_page = single != 0;
  return 0;
}
unsigned compute_resource_acquire(compute_res_attr_t*, unsigned) {
  calls++;
  assert(single_page);
  return requested <= page ? 42 : 0;
}
void* compute_resource_attr_get_vtcm_ptr(compute_res_attr_t*) { return null_ptr ? nullptr : &memory; }
int compute_resource_release(unsigned ctx) { assert(ctx == 42); releases++; return 0; }
}

static void check(unsigned capacity, unsigned available, unsigned largest, unsigned cap,
                  unsigned expected, unsigned attempts) {
  total = capacity * MB;
  avail = available * MB;
  page = largest * MB;
  calls = releases = 0;
  tf_vtcm v = {};
  const int rc = tf_frame_vtcm_acquire(&v, cap * MB);
  assert(rc == (expected ? 0 : TF_ERR_VTCM));
  assert(calls == attempts && v.size == expected * MB);
  assert(v.ctx == (expected ? 42u : 0u) && v.ptr == (expected ? &memory : nullptr));
  assert(tf_vtcm_release(&v) == 0);
  assert(releases == (null_ptr ? attempts : (expected ? 1u : 0u)));
  assert(!v.ctx && !v.ptr && !v.size);
}

int main() {
  check(8, 8, 8, 0, 8, 1);
  check(4, 4, 4, 0, 4, 1);
  check(8, 8, 8, 4, 4, 1);
  check(8, 4, 4, 0, 4, 1);
  check(8, 8, 4, 0, 4, 2);
  check(0, 0, 4, 0, 4, 2);   // query unavailable
  check(4, 4, 1, 0, 0, 1);   // four 1 MB pages cannot hold our gather regions
  check(8, 8, 1, 0, 0, 2);
  check(2, 2, 2, 0, 0, 0);
  check(8, 8, 8, 3, 0, 0);
  null_ptr = true;
  check(8, 8, 8, 0, 0, 2);   // a failed mapping releases each acquired context
}
