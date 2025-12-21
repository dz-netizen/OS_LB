#include <e1000.h>
#include <type.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/list.h>
#include <os/smp.h>
#include <os/irq.h>
#include <e1000.h>

static LIST_HEAD(send_block_queue);
static LIST_HEAD(recv_block_queue);

int do_net_send(void *txpacket, int length)
{
    int trans_len;
    while (1) {
        trans_len = e1000_transmit(txpacket, length);
        if (trans_len == 0) {
            /* Transmit ring full: enable TXQE interrupt and block */
            e1000_write_reg(e1000, E1000_IMS, E1000_IMS_TXQE);
            local_flush_dcache();
            do_block(&current_running[cpu_id]->list, &send_block_queue);
            do_scheduler();
            /* when unblocked, retry transmitting */
        } else {
            break;
        }
    }

    return trans_len;  // Bytes it has transmitted
}

int do_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens)
{
    // TODO: [p5-task2] Receive one network packet via e1000 device
    // TODO: [p5-task3] Call do_block when there is no packet on the way
    int rec_bytes;
    for(int i=0;i<pkt_num;){
        pkt_lens[i] = e1000_poll(rxbuffer);
        if(pkt_lens[i] == 0){
            e1000_write_reg(e1000, E1000_IMS, E1000_IMS_RXDMT0);
            local_flush_dcache();
            do_block(&current_running[cpu_id]->list, &recv_block_queue);
            do_scheduler();
        }
        else{
            rxbuffer += pkt_lens[i];
            rec_bytes += pkt_lens[i];
            i++;
        }
    }
    return rec_bytes;  // Bytes it has received
}


void net_handle_irq(void)
{
    local_flush_dcache();

    uint32_t icr = e1000_read_reg(e1000, E1000_ICR);

    /* Transmit Queue Empty: wake up blocked senders */
    if (icr & E1000_ICR_TXQE) {
        while (send_block_queue.next != &send_block_queue) {
            list_node_t *node = send_block_queue.next;
            do_unblock(node);
        }
        /* Mask TXQE interrupt until someone blocks again */
        e1000_write_reg(e1000, E1000_IMC, E1000_IMC_TXQE);
        local_flush_dcache();
    }

    /* RX descriptor minimum threshold / RX available: wake receivers */
    if (icr & E1000_ICR_RXDMT0) {
        while (recv_block_queue.next != &recv_block_queue) {
            list_node_t *node = recv_block_queue.next;
            do_unblock(node);
        }
        e1000_write_reg(e1000, E1000_IMC, E1000_IMC_RXDMT0);
        local_flush_dcache();
    }
}

/* Called by scheduler to unblock network blocked PCBs when resources appear */
void net_check_queues(void)
{
    /* TX: if there are blocked senders and TX descriptors free, wake them */
    if (send_block_queue.next != &send_block_queue) {
        int tx_free = e1000_tx_avail();
        while (tx_free > 0 && send_block_queue.next != &send_block_queue) {
            list_node_t *node = send_block_queue.next;
            do_unblock(node);
            tx_free--;
        }
    }

    /* RX: if there are blocked receivers and RX descriptors have data, wake them */
    if (recv_block_queue.next != &recv_block_queue) {
        int rx_ready = e1000_rx_avail();
        while (rx_ready > 0 && recv_block_queue.next != &recv_block_queue) {
            list_node_t *node = recv_block_queue.next;
            do_unblock(node);
            rx_ready--;
        }
    }
}