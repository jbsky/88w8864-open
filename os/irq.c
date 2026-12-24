/* irq.c - MAC interrupt dispatch, open-source (stock Thumb 0xB4A, called by the ARM IRQ hook
 * the boot ROM jumps to: blx dispatcher, then back into the ROM at 0xFFFF3C70).
 *
 * The cause register is read once.  Each of its 18 cause bits maps to a source id
 * (IRQ_SRC[bit]); a source with a registered descriptor gets handler(arg, causes), and when
 * that returns 2 the descriptor (read again: the handler may have replaced it) gets its
 * deferred handler(arg, 1, causes) if it has one.  Returns 0, as the ROM expects.
 */
#include "os.h"

#define IRQ_CAUSE	0x90008000
#define IRQ_DESC	((volatile u32 *)0x1C098)	/* per source id (6): descriptor or 0 */
#define IRQ_SRC		((volatile u32 *)0x1C0B0)	/* per cause bit: source id, right after */
#define IRQ_NBITS	18

struct irq_desc {
	u32 arg;
	u32 rsvd;
	u32 (*handler)(u32 arg, u32 causes);
	void (*deferred)(u32 arg, u32 one, u32 causes);
};

u32 irq_dispatch(void)
{
	u32 causes = REG32(IRQ_CAUSE);

	for (u32 bit = 0; causes && bit < IRQ_NBITS; bit++) {
		if (!(causes & (1u << bit)))
			continue;
		u32 src = IRQ_SRC[bit];
		volatile struct irq_desc *d = (volatile struct irq_desc *)IRQ_DESC[src];
		if (!d || d->handler(d->arg, causes) != 2)
			continue;
		d = (volatile struct irq_desc *)IRQ_DESC[src];
		if (d->deferred)
			d->deferred(d->arg, 1, causes);
	}
	return 0;
}
