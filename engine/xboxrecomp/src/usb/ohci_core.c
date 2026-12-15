/* SPDX-License-Identifier: MIT */
/* ohci_core.c -- see ohci_core.h. */
#include "ohci_core.h"

#define OHCI_GUEST_PHYS_BASE 0x80000000u   /* XBOX_CONTIG_BASE */
#define OHCI_LOW_PHYS_LIMIT  0x00010000u

uint32_t ohci_bus_to_guest(uint32_t bus, int (*is_physical)(uint32_t bus))
{
    if (bus == 0)
        return 0;
    if (bus < OHCI_LOW_PHYS_LIMIT || (is_physical && is_physical(bus)))
        return OHCI_GUEST_PHYS_BASE + bus;
    return bus;
}

void ohci_done_push(uint32_t *held, uint32_t td, ohci_wr32_fn wr)
{
    wr(td + 8, *held);
    *held = td;
}

int ohci_done_publish(uint32_t *held, uint32_t *intr_status, uint32_t hcca, ohci_wr32_fn wr)
{
    if (!*held || (*intr_status & OHCI_INTR_WDH))
        return 0;
    if (hcca)
        wr(hcca + OHCI_HCCA_DONEHEAD, *held);
    *held = 0;
    *intr_status |= OHCI_INTR_WDH;
    return 1;
}

int ohci_pick_pad(int npads, const int *live, const uint8_t *address,
                  const uint32_t *reset_seq, uint8_t fa)
{
    int i, best = -1;

    for (i = 0; i < npads; i++) {
        if (!live[i] || address[i] != fa)
            continue;
        if (best < 0 || reset_seq[i] > reset_seq[best])
            best = i;
    }
    return best;
}
