// sparsehash's configure output (sparsehash ships only the template); values for glibc + libstdc++/libc++.
#pragma once
#include <functional>
#define GOOGLE_NAMESPACE ::google
#define HASH_NAMESPACE std
#define HASH_FUN_H <functional>
#define SPARSEHASH_HASH HASH_NAMESPACE::hash
#define HAVE_INTTYPES_H 1
#define HAVE_LONG_LONG 1
#define HAVE_MEMCPY 1
#define HAVE_STDINT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UINT16_T 1
#define HAVE_U_INT16_T 1
#define _END_GOOGLE_NAMESPACE_ }
#define _START_GOOGLE_NAMESPACE_ namespace google {
