#pragma once

/* Consume a fresh suggestion under the session lock, or return 0 for normal Tab.
 * The caller supplies 17 bytes. The session returns at most 16 suffix letters. */
unsigned rp_accept(char *out);
