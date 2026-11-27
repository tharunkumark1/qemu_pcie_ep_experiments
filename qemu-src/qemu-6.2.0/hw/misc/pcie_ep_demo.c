/*
 * pcie_ep_demo: a tiny PCIe endpoint device for QEMU.
 *
 * It exposes one 4 KiB MMIO BAR, a few registers, legacy INTx + MSI,
 * and a timer-driven DMA copy (guest -> device -> guest) so that all
 * of the common PCIe transactions can be observed from both sides.
 */

#include "qemu/osdep.h"
#include "qemu/units.h"
#include "hw/pci/pci.h"
#include "hw/pci/pcie.h"
#include "hw/pci/msi.h"
#include "qemu/timer.h"
#include "qom/object.h"
#include "qemu/module.h"
#include "qapi/error.h"

#define TYPE_PCIE_EP_DEMO "pcie-ep-demo"
typedef struct PCIEEpDemoState PCIEEpDemoState;
DECLARE_INSTANCE_CHECKER(PCIEEpDemoState, PCIE_EP_DEMO, TYPE_PCIE_EP_DEMO)

#define DMA_SIZE 4096
#define MMIO_SIZE (4 * KiB)

enum {
    REG_MAGIC       = 0x00,
    REG_CTRL        = 0x04,
    REG_STATUS      = 0x08,
    REG_IRQ_STATUS  = 0x0c,
    REG_DMA_SRC_LO  = 0x10,
    REG_DMA_SRC_HI  = 0x14,
    REG_DMA_DST_LO  = 0x18,
    REG_DMA_DST_HI  = 0x1c,
    REG_DMA_CNT     = 0x20,
    REG_DMA_CMD     = 0x24,
};

#define REG_MAGIC_VALUE 0x514d5545 /* "QMUE" */

#define IRQ_MANUAL  0x00000001
#define IRQ_DMA     0x00000002

#define CTRL_RAISE_IRQ 0x00000001
#define CTRL_LOWER_IRQ 0x00000002

#define DMA_CMD_START  0x00000001
#define DMA_CMD_IRQ    0x00000002

struct PCIEEpDemoState {
    PCIDevice pdev;
    MemoryRegion mmio;

    uint32_t ctrl;
    uint32_t status;
    uint32_t irq_status;

    uint64_t dma_src;
    uint64_t dma_dst;
    uint32_t dma_cnt;
    uint32_t dma_cmd;

    QEMUTimer dma_timer;
    char dma_buf[DMA_SIZE];
};

static void ep_log(const char *fmt, ...)
{
    va_list ap;

    fprintf(stderr, "[pcie-ep-demo] ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, "\n");
    fflush(stderr);
}

static void pcie_ep_demo_update_irq(PCIEEpDemoState *s)
{
    if (s->irq_status) {
        if (msi_enabled(&s->pdev)) {
            msi_notify(&s->pdev, 0);
        } else {
            pci_set_irq(&s->pdev, 1);
        }
    } else if (!msi_enabled(&s->pdev)) {
        pci_set_irq(&s->pdev, 0);
    }
}

static uint64_t pcie_ep_demo_mmio_read(void *opaque, hwaddr addr, unsigned size)
{
    PCIEEpDemoState *s = opaque;
    uint64_t val = 0;

    switch (addr) {
    case REG_MAGIC:
        val = REG_MAGIC_VALUE;
        break;
    case REG_CTRL:
        val = s->ctrl;
        break;
    case REG_STATUS:
        val = s->status;
        break;
    case REG_IRQ_STATUS:
        val = s->irq_status;
        break;
    case REG_DMA_SRC_LO:
        val = s->dma_src & 0xffffffffu;
        break;
    case REG_DMA_SRC_HI:
        val = (s->dma_src >> 32) & 0xffffffffu;
        break;
    case REG_DMA_DST_LO:
        val = s->dma_dst & 0xffffffffu;
        break;
    case REG_DMA_DST_HI:
        val = (s->dma_dst >> 32) & 0xffffffffu;
        break;
    case REG_DMA_CNT:
        val = s->dma_cnt;
        break;
    case REG_DMA_CMD:
        val = s->dma_cmd;
        break;
    default:
        val = 0;
        break;
    }

    ep_log("MMIO READ  addr=0x%04lx size=%u -> 0x%08lx", (unsigned long)addr,
           size, (unsigned long)val);
    return val;
}

static void pcie_ep_demo_dma_timer(void *opaque)
{
    PCIEEpDemoState *s = opaque;
    uint32_t cnt = s->dma_cnt;

    if (cnt > DMA_SIZE) {
        cnt = DMA_SIZE;
    }

    ep_log("DMA start src=0x%016lx dst=0x%016lx cnt=%u", (unsigned long)s->dma_src,
           (unsigned long)s->dma_dst, cnt);

    if (cnt) {
        pci_dma_read(&s->pdev, s->dma_src, s->dma_buf, cnt);
        ep_log("DMA read  from guest src done");
        pci_dma_write(&s->pdev, s->dma_dst, s->dma_buf, cnt);
        ep_log("DMA write to guest dst done");
    }

    s->status |= 0x00000001u; /* DMA complete */
    s->dma_cmd &= ~DMA_CMD_START;

    if (s->dma_cmd & DMA_CMD_IRQ) {
        s->irq_status |= IRQ_DMA;
        pcie_ep_demo_update_irq(s);
    }
}

static void pcie_ep_demo_mmio_write(void *opaque, hwaddr addr, uint64_t val,
                                    unsigned size)
{
    PCIEEpDemoState *s = opaque;

    ep_log("MMIO WRITE addr=0x%04lx size=%u val=0x%08lx", (unsigned long)addr,
           size, (unsigned long)val);

    switch (addr) {
    case REG_CTRL:
        s->ctrl = (uint32_t)val;
        if (val & CTRL_RAISE_IRQ) {
            s->irq_status |= IRQ_MANUAL;
            pcie_ep_demo_update_irq(s);
        }
        if (val & CTRL_LOWER_IRQ) {
            s->irq_status &= ~IRQ_MANUAL;
            pcie_ep_demo_update_irq(s);
        }
        break;
    case REG_IRQ_STATUS:
        s->irq_status &= ~(uint32_t)val;
        pcie_ep_demo_update_irq(s);
        break;
    case REG_DMA_SRC_LO:
        s->dma_src = (s->dma_src & 0xffffffff00000000ULL) | (val & 0xffffffffu);
        break;
    case REG_DMA_SRC_HI:
        s->dma_src = (s->dma_src & 0x00000000ffffffffULL) |
                     ((val & 0xffffffffu) << 32);
        break;
    case REG_DMA_DST_LO:
        s->dma_dst = (s->dma_dst & 0xffffffff00000000ULL) | (val & 0xffffffffu);
        break;
    case REG_DMA_DST_HI:
        s->dma_dst = (s->dma_dst & 0x00000000ffffffffULL) |
                     ((val & 0xffffffffu) << 32);
        break;
    case REG_DMA_CNT:
        s->dma_cnt = (uint32_t)val;
        break;
    case REG_DMA_CMD:
        s->dma_cmd = (uint32_t)val;
        s->status &= ~0x00000001u;
        if (val & DMA_CMD_START) {
            timer_mod(&s->dma_timer,
                      qemu_clock_get_ms(QEMU_CLOCK_VIRTUAL) + 1);
        }
        break;
    default:
        break;
    }
}

static const MemoryRegionOps pcie_ep_demo_mmio_ops = {
    .read = pcie_ep_demo_mmio_read,
    .write = pcie_ep_demo_mmio_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
    },
    .impl = {
        .min_access_size = 4,
        .max_access_size = 4,
    },
};

static uint32_t pcie_ep_demo_config_read(PCIDevice *pdev, uint32_t address,
                                         int len)
{
    uint32_t val = pci_default_read_config(pdev, address, len);

    ep_log("CONFIG READ  addr=0x%02x len=%d -> 0x%08x", address, len, val);
    return val;
}

static void pcie_ep_demo_config_write(PCIDevice *pdev, uint32_t address,
                                      uint32_t val, int len)
{
    ep_log("CONFIG WRITE addr=0x%02x len=%d val=0x%08x", address, len, val);
    pci_default_write_config(pdev, address, val, len);
}

static void pcie_ep_demo_realize(PCIDevice *pdev, Error **errp)
{
    PCIEEpDemoState *s = PCIE_EP_DEMO(pdev);
    uint8_t *pci_conf = pdev->config;

    pci_config_set_interrupt_pin(pci_conf, 1);

    if (pcie_endpoint_cap_init(pdev, 0) < 0) {
        error_setg(errp, "failed to initialize PCIe endpoint capability");
        return;
    }

    if (msi_init(pdev, 0, 1, true, false, errp)) {
        return;
    }

    timer_init_ms(&s->dma_timer, QEMU_CLOCK_VIRTUAL, pcie_ep_demo_dma_timer, s);

    memory_region_init_io(&s->mmio, OBJECT(s), &pcie_ep_demo_mmio_ops, s,
                          "pcie-ep-demo-mmio", MMIO_SIZE);
    pci_register_bar(pdev, 0, PCI_BASE_ADDRESS_SPACE_MEMORY, &s->mmio);

    ep_log("device realized");
}

static void pcie_ep_demo_unrealize(PCIDevice *pdev)
{
    PCIEEpDemoState *s = PCIE_EP_DEMO(pdev);

    timer_del(&s->dma_timer);
    msi_uninit(pdev);
    ep_log("device unrealized");
}

static void pcie_ep_demo_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);
    PCIDeviceClass *k = PCI_DEVICE_CLASS(klass);

    k->realize = pcie_ep_demo_realize;
    k->exit = pcie_ep_demo_unrealize;
    k->config_read = pcie_ep_demo_config_read;
    k->config_write = pcie_ep_demo_config_write;

    k->vendor_id = 0x1234;
    k->device_id = 0xbeef;
    k->revision = 0x10;
    k->class_id = 0x0d;

    dc->desc = "PCIe EP demo device";
    set_bit(DEVICE_CATEGORY_MISC, dc->categories);
}

static const TypeInfo pcie_ep_demo_info = {
    .name = TYPE_PCIE_EP_DEMO,
    .parent = TYPE_PCI_DEVICE,
    .instance_size = sizeof(PCIEEpDemoState),
    .class_init = pcie_ep_demo_class_init,
    .interfaces = (InterfaceInfo[]) {
        { INTERFACE_PCIE_DEVICE },
        { }
    },
};

static void pcie_ep_demo_register_types(void)
{
    type_register_static(&pcie_ep_demo_info);
}

type_init(pcie_ep_demo_register_types)
