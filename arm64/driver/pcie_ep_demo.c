#include <linux/module.h>
#include <linux/pci.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/delay.h>
#include <linux/completion.h>
#include <linux/dma-mapping.h>
#include <linux/slab.h>

#define DRV_NAME "pcie_ep_demo"
#define PCIE_EP_DEMO_VENDOR_ID 0x1234
#define PCIE_EP_DEMO_DEVICE_ID 0xbeef

#define REG_MAGIC      0x00
#define REG_CTRL       0x04
#define REG_STATUS     0x08
#define REG_IRQ_STATUS 0x0c
#define REG_DMA_SRC_LO 0x10
#define REG_DMA_SRC_HI 0x14
#define REG_DMA_DST_LO 0x18
#define REG_DMA_DST_HI 0x1c
#define REG_DMA_CNT    0x20
#define REG_DMA_CMD    0x24

#define REG_MAGIC_VALUE 0x514d5545

#define IRQ_MANUAL 0x00000001
#define IRQ_DMA    0x00000002

#define CTRL_RAISE_IRQ 0x00000001
#define CTRL_LOWER_IRQ 0x00000002

#define DMA_CMD_START 0x00000001
#define DMA_CMD_IRQ   0x00000002

struct pcie_ep_demo_dev {
    struct pci_dev *pdev;
    void __iomem *bar;
    int irq;
    struct completion dma_done;
    bool dma_done_seen;

    dma_addr_t src_dma;
    dma_addr_t dst_dma;
    void *src_buf;
    void *dst_buf;
};

static irqreturn_t pcie_ep_demo_irq(int irq, void *dev_id)
{
    struct pcie_ep_demo_dev *dev = dev_id;
    u32 status;

    status = ioread32(dev->bar + REG_IRQ_STATUS);
    dev_info(&dev->pdev->dev, "IRQ received: status=0x%08x\n", status);

    iowrite32(status, dev->bar + REG_IRQ_STATUS);

    if (status & IRQ_DMA) {
        dev->dma_done_seen = true;
        complete(&dev->dma_done);
    }

    return IRQ_HANDLED;
}

static int pcie_ep_demo_probe(struct pci_dev *pdev,
                              const struct pci_device_id *id)
{
    struct pcie_ep_demo_dev *dev;
    u32 magic;
    int ret;
    u32 src_lo, src_hi, dst_lo, dst_hi;

    dev = devm_kzalloc(&pdev->dev, sizeof(*dev), GFP_KERNEL);
    if (!dev) {
        return -ENOMEM;
    }

    ret = pci_enable_device(pdev);
    if (ret) {
        dev_err(&pdev->dev, "pci_enable_device failed: %d\n", ret);
        return ret;
    }

    ret = pci_request_regions(pdev, DRV_NAME);
    if (ret) {
        dev_err(&pdev->dev, "pci_request_regions failed: %d\n", ret);
        goto err_disable;
    }

    dev->bar = pci_iomap(pdev, 0, 0);
    if (!dev->bar) {
        dev_err(&pdev->dev, "pci_iomap BAR0 failed\n");
        ret = -ENOMEM;
        goto err_regions;
    }

    magic = ioread32(dev->bar + REG_MAGIC);
    dev_info(&pdev->dev, "BAR0 magic=0x%08x (expected 0x%08x)\n",
             magic, REG_MAGIC_VALUE);

    pci_set_master(pdev);

    ret = dma_set_mask_and_coherent(&pdev->dev, DMA_BIT_MASK(32));
    if (ret) {
        dev_err(&pdev->dev, "dma_set_mask failed: %d\n", ret);
        goto err_unmap;
    }

    dev_info(&pdev->dev, "Before dev->src_dma=%pad, dev->src_buf=%p\n",
             &dev->src_dma, dev->src_buf);

    dev->src_buf = dma_alloc_coherent(&pdev->dev, 4096, &dev->src_dma,
                                      GFP_KERNEL);

    dev_info(&pdev->dev, "After dev->src_dma=%pad, dev->src_buf=%p\n",
             &dev->src_dma, dev->src_buf);

    dev_info(&pdev->dev, "Before dev->dst_dma=%pad, dev->dst_buf=%p\n",
             &dev->dst_dma, dev->dst_buf);
    dev->dst_buf = dma_alloc_coherent(&pdev->dev, 4096, &dev->dst_dma,
                                      GFP_KERNEL);
    dev_info(&pdev->dev, "After dev->dst_dma=%pad, dev->dst_buf=%p\n",
             &dev->dst_dma, dev->dst_buf);

    if (!dev->src_buf || !dev->dst_buf) {
        dev_err(&pdev->dev, "dma_alloc_coherent failed\n");
        ret = -ENOMEM;
        goto err_dma;
    }

    memset(dev->src_buf, 0xa5, 4096);
    memset(dev->dst_buf, 0x00, 4096);

    ret = pci_alloc_irq_vectors(pdev, 1, 1, PCI_IRQ_ALL_TYPES);
    if (ret < 0) {
        dev_err(&pdev->dev, "pci_alloc_irq_vectors failed: %d\n", ret);
        goto err_dma;
    }
    dev->irq = pci_irq_vector(pdev, 0);

    ret = devm_request_irq(&pdev->dev, dev->irq, pcie_ep_demo_irq,
                           IRQF_SHARED, DRV_NAME, dev);
    if (ret) {
        dev_err(&pdev->dev, "request_irq failed: %d\n", ret);
        goto err_irq;
    }

    dev->pdev = pdev;
    pci_set_drvdata(pdev, dev);
    init_completion(&dev->dma_done);

    dev_info(&pdev->dev, "triggering manual interrupt\n");
    iowrite32(CTRL_RAISE_IRQ, dev->bar + REG_CTRL);
    msleep(20);
    iowrite32(CTRL_LOWER_IRQ, dev->bar + REG_CTRL);

    dev_info(&pdev->dev, "starting DMA: src=0x%08llx dst=0x%08llx cnt=256\n",
             (unsigned long long)dev->src_dma,
             (unsigned long long)dev->dst_dma);

    src_lo = (u32)(dev->src_dma & 0xffffffffu);
    src_hi = (u32)((dev->src_dma >> 32) & 0xffffffffu);
    dst_lo = (u32)(dev->dst_dma & 0xffffffffu);
    dst_hi = (u32)((dev->dst_dma >> 32) & 0xffffffffu);

    iowrite32(src_lo, dev->bar + REG_DMA_SRC_LO);
    iowrite32(src_hi, dev->bar + REG_DMA_SRC_HI);
    iowrite32(dst_lo, dev->bar + REG_DMA_DST_LO);
    iowrite32(dst_hi, dev->bar + REG_DMA_DST_HI);
    iowrite32(256, dev->bar + REG_DMA_CNT);
    iowrite32(DMA_CMD_START | DMA_CMD_IRQ, dev->bar + REG_DMA_CMD);

    if (!wait_for_completion_timeout(&dev->dma_done, msecs_to_jiffies(1000))) {
        dev_err(&pdev->dev, "DMA completion timeout\n");
    } else {
        if (memcmp(dev->src_buf, dev->dst_buf, 256) == 0) {
            dev_info(&pdev->dev, "DMA verification: PASS (256 bytes match)\n");
        } else {
            dev_err(&pdev->dev, "DMA verification: FAIL\n");
        }
    }

    dev_info(&pdev->dev, "probe complete\n");
    return 0;

err_irq:
    pci_free_irq_vectors(pdev);
err_dma:
    if (dev->src_buf) {
        dma_free_coherent(&pdev->dev, 4096, dev->src_buf, dev->src_dma);
    }
    if (dev->dst_buf) {
        dma_free_coherent(&pdev->dev, 4096, dev->dst_buf, dev->dst_dma);
    }
err_unmap:
    pci_iounmap(pdev, dev->bar);
err_regions:
    pci_release_regions(pdev);
err_disable:
    pci_disable_device(pdev);
    return ret;
}

static void pcie_ep_demo_remove(struct pci_dev *pdev)
{
    struct pcie_ep_demo_dev *dev = pci_get_drvdata(pdev);

    if (dev) {
        if (dev->src_buf) {
            dma_free_coherent(&pdev->dev, 4096, dev->src_buf, dev->src_dma);
        }
        if (dev->dst_buf) {
            dma_free_coherent(&pdev->dev, 4096, dev->dst_buf, dev->dst_dma);
        }
        if (dev->bar) {
            pci_iounmap(pdev, dev->bar);
        }
    }

    pci_free_irq_vectors(pdev);
    pci_release_regions(pdev);
    pci_disable_device(pdev);
    dev_info(&pdev->dev, "removed\n");
}

static const struct pci_device_id pcie_ep_demo_ids[] = {
    { PCI_DEVICE(PCIE_EP_DEMO_VENDOR_ID, PCIE_EP_DEMO_DEVICE_ID) },
    { 0, }
};
MODULE_DEVICE_TABLE(pci, pcie_ep_demo_ids);

static struct pci_driver pcie_ep_demo_driver = {
    .name = DRV_NAME,
    .id_table = pcie_ep_demo_ids,
    .probe = pcie_ep_demo_probe,
    .remove = pcie_ep_demo_remove,
};

module_pci_driver(pcie_ep_demo_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("qemu_exp");
MODULE_DESCRIPTION("Tiny PCIe endpoint demo driver");
MODULE_VERSION("0.1");
