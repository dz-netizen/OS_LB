#include <e1000.h>
#include <type.h>
#include <os/string.h>
#include <os/time.h>
#include <assert.h>
#include <pgtable.h>

// E1000 Registers Base Pointer
volatile uint8_t *e1000;  // use virtual memory address

// E1000 Tx & Rx Descriptors
static struct e1000_tx_desc tx_desc_array[TXDESCS] __attribute__((aligned(16)));
static struct e1000_rx_desc rx_desc_array[RXDESCS] __attribute__((aligned(16)));

// E1000 Tx & Rx packet buffer
static char tx_pkt_buffer[TXDESCS][TX_PKT_SIZE];
static char rx_pkt_buffer[RXDESCS][RX_PKT_SIZE];

// Fixed Ethernet MAC Address of E1000
static const uint8_t enetaddr[6] = {0x00, 0x0a, 0x35, 0x00, 0x1e, 0x53};

/**
 * e1000_reset - Reset Tx and Rx Units; mask and clear all interrupts.
 **/
static void e1000_reset(void)
{
	/* Turn off the ethernet interface */
    e1000_write_reg(e1000, E1000_RCTL, 0);
    e1000_write_reg(e1000, E1000_TCTL, 0);

	/* Clear the transmit ring */
    e1000_write_reg(e1000, E1000_TDH, 0);
    e1000_write_reg(e1000, E1000_TDT, 0);

	/* Clear the receive ring */
    e1000_write_reg(e1000, E1000_RDH, 0);
    e1000_write_reg(e1000, E1000_RDT, 0);

	/**
     * Delay to allow any outstanding PCI transactions to complete before
	 * resetting the device
	 */
    latency(1);

	/* Clear interrupt mask to stop board from generating interrupts */
    e1000_write_reg(e1000, E1000_IMC, 0xffffffff);

    /* Clear any pending interrupt events. */
    while (0 != e1000_read_reg(e1000, E1000_ICR)) ;
}

/**
 * e1000_configure_tx - Configure 8254x Transmit Unit after Reset
 **/
static void e1000_configure_tx(void)
{
    /* TODO: [p5-task1] Initialize tx descriptors */
    for(int i = 0; i < TXDESCS; i++){
        tx_desc_array[i].addr = kva2pa((uintptr_t)tx_pkt_buffer[i]);
        tx_desc_array[i].length = 0;
        tx_desc_array[i].cso = 0;
        tx_desc_array[i].cmd = E1000_TXD_CMD_RS;    //legacy & STA 字段有效
        tx_desc_array[i].status = E1000_TXD_STAT_DD; // 初始化,传输已完成
        tx_desc_array[i].css = 0;
        tx_desc_array[i].special = 0;
    }
    /* TODO: [p5-task1] Set up the Tx descriptor base address and length */
    uint64_t tx_base_addr = kva2pa((uintptr_t)tx_desc_array);
    uint32_t tx_base_addr_hi = tx_base_addr >> 32;
    uint32_t tx_base_addr_lo = tx_base_addr & 0xFFFFFFFF;
    e1000_write_reg(e1000, E1000_TDBAL, tx_base_addr_lo);
    e1000_write_reg(e1000, E1000_TDBAH, tx_base_addr_hi);
    e1000_write_reg(e1000, E1000_TDLEN, sizeof(tx_desc_array));

    /* TODO: [p5-task1] Set up the HW Tx Head and Tail descriptor pointers */
    e1000_write_reg(e1000, E1000_TDH, 0);
    e1000_write_reg(e1000, E1000_TDT, 0);

    /* TODO: [p5-task1] Program the Transmit Control Register */
    e1000_write_reg(e1000, 
        E1000_TCTL, 
        E1000_TCTL_EN |
        E1000_TCTL_PSP |
        (0x10 << 4) |   // CT = 0x10
        (0x40 << 12));   // COLD = 0x40
    
    /* Enable RXDMT0 Interrupt */
    e1000_write_reg(e1000, E1000_IMS, E1000_IMS_TXQE);  

    local_flush_dcache();
}

/**
 * e1000_configure_rx - Configure 8254x Receive Unit after Reset
 **/
static void e1000_configure_rx(void)
{
    /* TODO: [p5-task2] Set e1000 MAC Address to RAR[0] */
    uint32_t ral0 = (enetaddr[0] | (enetaddr[1] << 8) | (enetaddr[2] << 16) | (enetaddr[3] << 24));
    uint32_t rah0 = (enetaddr[4] | (enetaddr[5] << 8))  | E1000_RAH_AV;
    e1000_write_reg_array(e1000, E1000_RA, 0, ral0);
    e1000_write_reg_array(e1000, E1000_RA, 1, rah0);

    /* TODO: [p5-task2] Initialize rx descriptors */
    for(int i = 0; i < RXDESCS; i++){
        rx_desc_array[i].addr = kva2pa((uintptr_t)rx_pkt_buffer[i]);
        rx_desc_array[i].length = 0;
        rx_desc_array[i].csum = 0;
        rx_desc_array[i].status = 0;
        rx_desc_array[i].errors = 0;
        rx_desc_array[i].special = 0;
    }

    /* TODO: [p5-task2] Set up the Rx descriptor base address and length */
    uint64_t rx_base_addr = kva2pa((uintptr_t)rx_desc_array);
    uint32_t rx_base_addr_hi = rx_base_addr >> 32;
    uint32_t rx_base_addr_lo = rx_base_addr & 0xFFFFFFFF;
    e1000_write_reg(e1000, E1000_RDBAL, rx_base_addr_lo);
    e1000_write_reg(e1000, E1000_RDBAH, rx_base_addr_hi);
    e1000_write_reg(e1000, E1000_RDLEN, sizeof(rx_desc_array));

    /* TODO: [p5-task2] Set up the HW Rx Head and Tail descriptor pointers */
    e1000_write_reg(e1000, E1000_RDH, 0);
    e1000_write_reg(e1000, E1000_RDT, RXDESCS-1);

    /* TODO: [p5-task2] Program the Receive Control Register */
    e1000_write_reg(e1000, E1000_RCTL,
        E1000_RCTL_EN |
        E1000_RCTL_BAM);

    /* Enable RXDMT0 Interrupt */
    e1000_write_reg(e1000, E1000_IMS, E1000_IMS_RXDMT0);
    local_flush_dcache();
}

/**
 * e1000_init - Initialize e1000 device and descriptors
 **/
void e1000_init(void)
{
    /* Reset E1000 Tx & Rx Units; mask & clear all interrupts */
    e1000_reset();

    /* Configure E1000 Tx Unit */
    e1000_configure_tx();

    /* Configure E1000 Rx Unit */
    e1000_configure_rx();
}

/**
 * e1000_transmit - Transmit packet through e1000 net device
 * @param txpacket - The buffer address of packet to be transmitted
 * @param length - Length of this packet
 * @return - Number of bytes that are transmitted successfully
 **/
int e1000_transmit(void *txpacket, int length)
{
    /* TODO: [p5-task1] Transmit one packet from txpacket */
    local_flush_dcache();

    int tail = e1000_read_reg(e1000, E1000_TDT);
    if((tx_desc_array[tail].status & E1000_TXD_STAT_DD) == 0){
        return 0;
    }
    tx_desc_array[tail].status = 0;

    char *buffer = tx_pkt_buffer[tail];

    tx_desc_array[tail].length = length > TX_PKT_SIZE ? TX_PKT_SIZE : length;

    memcpy((uint8_t *)buffer,
        (const uint8_t *)txpacket,
        tx_desc_array[tail].length);

    if (tx_desc_array[tail].length == length)
        tx_desc_array[tail].cmd |= E1000_TXD_CMD_EOP;

    e1000_write_reg(e1000, E1000_TDT, (tail + 1) % TXDESCS);

    local_flush_dcache();

    return tx_desc_array[tail].length;
}

/* Return number of TX descriptors currently free (status DD set) */
int e1000_tx_avail(void)
{
    int avail = 0;
    for (int i = 0; i < TXDESCS; i++) {
        if (tx_desc_array[i].status & E1000_TXD_STAT_DD)
            avail++;
    }
    return avail;
}

/* Return number of RX descriptors with data (status DD set) */
int e1000_rx_avail(void)
{
    int avail = 0;
    for (int i = 0; i < RXDESCS; i++) {
        if (rx_desc_array[i].status & E1000_RXD_STAT_DD)
            avail++;
    }
    return avail;
}

/**
 * e1000_poll - Receive packet through e1000 net device
 * @param rxbuffer - The address of buffer to store received packet
 * @return - Length of received packet
 **/
int e1000_poll(void *rxbuffer)
{
    /* TODO: [p5-task2] Receive one packet and put it into rxbuffer */
    local_flush_dcache();

    int tail = (e1000_read_reg(e1000, E1000_RDT)+1) % RXDESCS;
    if((rx_desc_array[tail].status & E1000_RXD_STAT_DD) == 0){
        return 0;
    }
    rx_desc_array[tail].status = 0;
    memcpy((uint8_t *)rxbuffer,
        (const uint8_t *)rx_pkt_buffer[tail],
        rx_desc_array[tail].length > RX_PKT_SIZE ? RX_PKT_SIZE : rx_desc_array[tail].length);
    e1000_write_reg(e1000, E1000_RDT, tail);
    local_flush_dcache();
    return rx_desc_array[tail].length;
}