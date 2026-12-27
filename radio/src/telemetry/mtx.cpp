/*
  OlliW42
*/

#include "edgetx.h"
#include "mtx.h"

#if defined(CROSSFIRE)
  #include "crossfire.h"
#endif

#if defined(CROSSFIRE)

//============================================================
//==
//============================================================

// for usb look for: static const etx_serial_driver_t usbSerialDriver;


static const etx_serial_driver_t* crsfMbEnvelopeSerialDrv = nullptr;
static void* crsfMbEnvelopeSerialCtx = nullptr;

void crsfMbEnvelopeReceiveSerialDataCb(uint8_t* buf, uint32_t len);


void crsfMbEnvelopeSetSerialDriver(void* ctx, const etx_serial_driver_t* drv)
{
    crsfMbEnvelopeSerialCtx = nullptr;
    crsfMbEnvelopeSerialDrv = nullptr;

    if (!drv) return;

    if (!crsfMbEnvelopeBuffer.usbRxFifoPtr) {
        crsfMbEnvelopeBuffer.usbRxFifoPtr = new DynamicFifo<uint8_t>(CRSF_MBENVELOPE_USB_RX_FIFO_SIZE);
        //crsfMbEnvelopeBuffer.usbRxFifoPtr = new Fifo<uint8_t,  // MissionPlanner is rude>;
        if (!crsfMbEnvelopeBuffer.usbRxFifoPtr) return; // Houston, allocation failed
    }

    crsfMbEnvelopeSerialCtx = ctx;
    crsfMbEnvelopeSerialDrv = drv;

    auto _setRxCb = drv->setReceiveCb;
    if (_setRxCb) _setRxCb(ctx, crsfMbEnvelopeReceiveSerialDataCb);
}


void crsfMbEnvelopeReceiveSerialDataCb(uint8_t* buf, uint32_t len)
{
    if (!crsfMbEnvelopeBuffer.usbRxFifoPtr) return;

    while (len--) {
        crsfMbEnvelopeBuffer.usbRxFifoPtr->push(*buf++);
    }
}


void crsfMbEnvelopeSendBuffer(const uint8_t* buf, uint32_t len)
{
    if (!crsfMbEnvelopeSerialDrv) return;

    // usb driver doesn't implement sendBuffer, so work around

    auto _sendByte = crsfMbEnvelopeSerialDrv->sendByte;
    if (!_sendByte) return;

    while (len--) {
        _sendByte(crsfMbEnvelopeSerialCtx, *buf++);
    }
}


void crsfMbEnvelopeWakeup()
{
}


//============================================================
//==
//============================================================

CrsfMbEnvelopeBuffer crsfMbEnvelopeBuffer;


bool CrsfMbEnvelopeBuffer::InitMavlink(uint32_t _rx_fifo_size, uint32_t _tx_fifo_size)
{
    rx_msg_cnt = 0;

    if (_rx_fifo_size < CRSF_MBENVELOPE_LUA_FIFO_MIN_SIZE) _rx_fifo_size = CRSF_MBENVELOPE_LUA_FIFO_MIN_SIZE;
    if (_rx_fifo_size > CRSF_MBENVELOPE_LUA_FIFO_MAX_SIZE) _rx_fifo_size = CRSF_MBENVELOPE_LUA_FIFO_MAX_SIZE;

    if (_tx_fifo_size < CRSF_MBENVELOPE_LUA_FIFO_MIN_SIZE) _tx_fifo_size = CRSF_MBENVELOPE_LUA_FIFO_MIN_SIZE;
    if (_tx_fifo_size > CRSF_MBENVELOPE_LUA_FIFO_MAX_SIZE) _tx_fifo_size = CRSF_MBENVELOPE_LUA_FIFO_MAX_SIZE;

    if (inputFifoPtr && (rx_fifo_size == _rx_fifo_size) &&
        outputFifoPtr && (tx_fifo_size == _tx_fifo_size) &&
        protocol == CRSF_MBENVELOPE_PROTOCOL_MAVLINK) { // no changes, so accept
        return true;
    }

    // sanitize, sizes must be 2^N
    if (_rx_fifo_size == 0 || (_rx_fifo_size & (_rx_fifo_size - 1)) != 0) {
        return false;
    }
    if (_tx_fifo_size == 0 || (_tx_fifo_size & (_tx_fifo_size - 1)) != 0) {
        return false;
    }

    // allocate
    inputFifoPtr = new DynamicFifo<uint8_t>(_rx_fifo_size);
    outputFifoPtr = new DynamicFifo<uint8_t>(_tx_fifo_size);

    // check if successful
    if (!inputFifoPtr || !outputFifoPtr) {
        if (inputFifoPtr) delete inputFifoPtr;
        if (outputFifoPtr) delete outputFifoPtr;
        inputFifoPtr = outputFifoPtr = nullptr;
        return false;
    }

    rx_fifo_size = _rx_fifo_size;
    tx_fifo_size = _tx_fifo_size;

    protocol = CRSF_MBENVELOPE_PROTOCOL_MAVLINK;

    return true;
}


bool CrsfMbEnvelopeBuffer::RegisterMavlinkMessage(uint32_t _msg_id)
{
    if (_msg_id == 0) return true; // HEARTBEATs do not need to be registered

    for (uint8_t i = 0; i < rx_msg_cnt; i++) {
        if (rx_msg[i] == _msg_id) return true; // msg id is already in registry
    }

    if (rx_msg_cnt >= CRSF_MBENVELOPE_MAVLINK_MSG_REGISTRY_SIZE) return false; // no free slot

    rx_msg[rx_msg_cnt] = _msg_id; // register msg_id
    rx_msg_cnt++;

    return true;
}


bool CrsfMbEnvelopeBuffer::AcceptMavlinkMessage(uint32_t _msg_id)
{
    if (_msg_id == 0) return true; // HEARTBEATs are always registered

    for (uint8_t i = 0; i < rx_msg_cnt; i++) {
        if (rx_msg[i] == _msg_id) return true; // msg id is in registry
    }

    return false;
}


//-- receiving from Tx module

bool processCrsfMbEnvelopeFrame(uint8_t* rxBuffer, uint8_t rxBufferCount)
{
    if (!crsfMbEnvelopeBuffer.doLua() && !crsfMbEnvelopeBuffer.doVcp()) return false; // no one wants it

    // rxBuffer[0]: address = 0xEA (that's what mLRS is using)
    // rxBuffer[1]: len -> uint8_t crsfPayloadLen
    // rxBuffer[2]: frame id -> uint8_t id = 0x82
    // rxBuffer[3]: payload -> cmd = 0x66
    // rxBuffer[4]: payload -> seq : 4
    //                         protocol : 3
    //                         start : 1
    // rxBuffer[5]: payload -> data_size
    // rxBuffer[6]: payload -> data[57]

    if (rxBuffer[1] + 2 > rxBufferCount) { // Huston
        crsfMbEnvelopeBuffer.rx_frame_len_error++;
        return false;
    }
    if (rxBuffer[5] + 3 + 2 != rxBuffer[1]) { // check if crsfPayloadLen matches data_size
        crsfMbEnvelopeBuffer.rx_payload_len_error++;
        return false;
    }
    if (rxBuffer[5] > 57) { // check data_size
        crsfMbEnvelopeBuffer.rx_data_len_error++;
        return false;
    }

    uint8_t protocol = (rxBuffer[4] >> 4) & 0x07; // check protocol
    if (crsfMbEnvelopeBuffer.doLua() && // only check if InitMavlink() called
        protocol != CRSF_MBENVELOPE_PROTOCOL_UNKNOWN && // for the moment be gentle
        protocol != crsfMbEnvelopeBuffer.protocol) {
        crsfMbEnvelopeBuffer.rx_protocol_error++;
        return false;
    }

    uint8_t seq = rxBuffer[4] & 0x0F; // check sequence
    if (crsfMbEnvelopeBuffer.rx_seq_last != UINT8_MAX) {
        uint8_t expected_seq = crsfMbEnvelopeBuffer.rx_seq_last + 1;
        if (expected_seq >= 16) expected_seq = 0;
        if (seq != expected_seq) {
            crsfMbEnvelopeBuffer.rx_packets_missed++;
        }
    }

    crsfMbEnvelopeBuffer.rx_seq_last = seq;
    crsfMbEnvelopeBuffer.rx_protocol_last = protocol;
    crsfMbEnvelopeBuffer.rx_first_last = (rxBuffer[4] >> 7) & 0x01;

    crsfMbEnvelopeBuffer.rx_packets_cnt++;

    if (crsfMbEnvelopeBuffer.doLua()) {
        for (uint16_t i = 0; i < rxBuffer[5]; i++) {
            crsfMbEnvelopeBuffer.inputFifoPtr->push(rxBuffer[6 + i]);
            crsfMbEnvelopeBuffer.rx_bytes_cnt++;
        }
    }

    // for the moment just forward it to usb
    if (crsfMbEnvelopeBuffer.doVcp()) {
        crsfMbEnvelopeSendBuffer(&rxBuffer[6], rxBuffer[5]);
        crsfMbEnvelopeBuffer.rx_data_len_error += rxBuffer[5];
    }

    return true;
}


//-- transmitting to Tx module

uint8_t createCrsfMbEnvelopeFrame(uint8_t* frame)
{
    // give usb priority over lua
    DynamicFifo<uint8_t>* fifo;
    if (crsfMbEnvelopeBuffer.doVcp()) {
        fifo = crsfMbEnvelopeBuffer.usbRxFifoPtr;
    } else
    if (crsfMbEnvelopeBuffer.doLua()) {
        fifo = crsfMbEnvelopeBuffer.outputFifoPtr;
    } else {
        return 0; // hm, doesn't do the correct thing, scheduler should not let happen though
    }

    int len = fifo->size();
    if (len > 30) len = 30; // MAVLink envelope can only hold 58 bytes max, EdgeTx crashes with 58, 30 is ok

    uint8_t* buf = frame;
    *buf++ = MODULE_ADDRESS;
    *buf++ = 5 + len; // 1(ID) + 2(chunk & size) + len + 1(CRC)
    uint8_t* crc_start = buf;
    *buf++ = 0x81;
    *buf++ = 0x66; // cmd
    static uint8_t seq = 0; // caveat: shared by multiple streams
    *buf++ = (seq & 0x0F); // seq, protocol = 0, so start doesn't matter
    seq++;
    *buf++ = len; // data_size

    uint8_t data = 0;
    for (int i = 0; i < len; i++) {
        fifo->pop(data);
        *buf++ = data;
    }

    *buf++ = crc8(crc_start, 4 + len);
    return buf - frame;
}


// simple "largest accumulated wait" scheduler
CrsfTask selectCrsfTask(bool do1, bool do2, bool do3)
{
const uint8_t weight[3] = {8, 1, 1};
static uint8_t waited[3] = {0, 0, 0};

    // give usb priority over lua
    if (crsfMbEnvelopeBuffer.doVcp()) {
        do1 = crsfMbEnvelopeBuffer.usbRxFifoPtr->size() > 0;
    } else
    if (crsfMbEnvelopeBuffer.doLua()) {
        do1 = crsfMbEnvelopeBuffer.outputFifoPtr->size() > 0;
    } else {
        return (do2) ? CRSF_TASK_OUTPUT_TELEMTRY_BUFFER : CRSF_TASK_DEFAULT;  // resume normal operation, don't do 0
    }

    bool ready[3] = { do1, do2, do3 };
    int8_t selected = -1;

    // select the ready buffer that has waited longest
    for (int i = 0; i < 3; i++) {
        if (ready[i] && (selected < 0 || waited[i] > waited[selected])) { // selected < 0 to ensure waited[selected] exists
            selected = i;
        }
    }

    // give all other tasks wait time
    for (int i = 0; i < 3; i++) {
        if (i != selected) { waited[i] += weight[i]; }
    }

    // normalize & sanitize such that lowest waited is 0 and none is > 128
    uint8_t lowest_wait = 255;
    for (int i = 0; i < 3; i++) {
       if (waited[i] < lowest_wait) { lowest_wait = waited[i]; }
    }
    for (int i = 0; i < 3; i++) {
        waited[i] -= lowest_wait;
        if (waited[i] > 128) { waited[i] = 128; } // ensure it doesn't run out of bounds
    }

    return (CrsfTask)selected;
}


#endif

