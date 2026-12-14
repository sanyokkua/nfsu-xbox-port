/* SPDX-License-Identifier: MIT */
/*
 * ohci_core.h -- the pure parts of the OHCI model in ohci.c: where a bus
 * address lives in guest memory, the done queue the controller holds until the
 * driver has taken the last one, and which pad a transfer is for. No guest
 * memory of its own: callers pass the accessors, so the unit test can use a
 * plain array (engine/tests/test_usb_pad.c).
 */
#ifndef XBOX_OHCI_CORE_H
#define XBOX_OHCI_CORE_H

#include <stdint.h>

/* Every address a USB driver gives the controller (HCCA, ED and TD links,
 * buffers) is a bus address from MmGetPhysicalAddress. For memory from the
 * contiguous arena that is its physical offset, reached in the guest at
 * 0x80000000 + bus; so is anything below 0x10000 (contiguous memory handed
 * out before the arena moved above the image). Anything else is already a
 * guest address. 0 stays 0 (no descriptor). */
uint32_t ohci_bus_to_guest(uint32_t bus, int (*is_physical)(uint32_t bus));

/* Guest word access by bus address, as the done queue needs it. */
typedef uint32_t (*ohci_rd32_fn)(uint32_t bus);
typedef void     (*ohci_wr32_fn)(uint32_t bus, uint32_t v);

#define OHCI_INTR_WDH      0x00000002u
#define OHCI_HCCA_DONEHEAD 0x84u

/* Retire one TD: link it in front of the held list (its NextTD = the old
 * head), newest first as OHCI orders the done queue. `held` is HcDoneHead. */
void ohci_done_push(uint32_t *held, uint32_t td, ohci_wr32_fn wr);

/* Hand the held list to the driver: only when something is held and WDH is
 * clear (while WDH is set, HccaDoneHead belongs to the driver). Writes it to
 * HccaDoneHead (when the HCCA is set), empties HcDoneHead, raises WDH.
 * Returns 1 when it published. */
int ohci_done_publish(uint32_t *held, uint32_t *intr_status, uint32_t hcca, ohci_wr32_fn wr);

/* Which pad a transfer to function address `fa` is for: among the pads that
 * are live (plugged, port enabled) and have that address, the one reset last.
 * Address 0 is thus the pad being enumerated. -1 = nobody answers. */
int ohci_pick_pad(int npads, const int *live, const uint8_t *address,
                  const uint32_t *reset_seq, uint8_t fa);

#endif /* XBOX_OHCI_CORE_H */
