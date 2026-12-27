/*
  OlliW42
*/

#pragma once


#if defined(CROSSFIRE)

//#include "edgetx.h"
#include "hal/usb_driver.h"
#include "dyn_fifo.h"


/* see
void gpsWakeup() called in void perMain() called in void menusTask()

void spacemouseWakeup() called per timer

cli: uses
// CLI receive call back
void (*cliReceiveCallBack)(uint8_t* buf, uint32_t len) = nullptr;
// CLI send call back
static void (*cliSendCb)(void*, uint8_t) = nullptr;
static void* cliSendCtx = nullptr;
*/


// CrsfMbEnvelope serial port

void crsfMbEnvelopeSetSerialDriver(void* ctx, const etx_serial_driver_t* drv);

void crsfMbEnvelopeWakeup();


// CrsfMbEnvelopeBuffer class

#define CRSF_MBENVELOPE_USB_RX_FIFO_SIZE  2048 // MissionPlanner is rude

#define CRSF_MBENVELOPE_LUA_FIFO_MIN_SIZE  512
#define CRSF_MBENVELOPE_LUA_FIFO_MAX_SIZE  4086

#define CRSF_MBENVELOPE_MAVLINK_MSG_REGISTRY_SIZE  32


enum CrsfMbEnevelopeProtocol {
    CRSF_MBENVELOPE_PROTOCOL_UNKNOWN = 0,
    CRSF_MBENVELOPE_PROTOCOL_MAVLINK,
    CRSF_MBENVELOPE_PROTOCOL_MSP,
};


class CrsfMbEnvelopeBuffer {
  public:
    // mimic destination of outputTelemetryBuffer, is that needed??
    void setDestination(uint8_t _destination)
    {
        destination = _destination;
    }

    bool isModuleDestination(uint8_t module)
    {
        return destination != TELEMETRY_ENDPOINT_NONE && destination != TELEMETRY_ENDPOINT_SPORT && (destination >> 2) == module;
    }

    uint8_t destination = TELEMETRY_ENDPOINT_NONE;

    //-- stats

    uint32_t rx_frame_len_error = 0;
    uint32_t rx_payload_len_error = 0;
    uint32_t rx_data_len_error = 0;
    uint32_t rx_protocol_error = 0;
    uint32_t rx_packets_missed = 0;

    uint32_t rx_packets_cnt = 0;
    uint32_t rx_bytes_cnt = 0;

    uint8_t rx_seq_last = UINT8_MAX; // unknown
    uint8_t rx_protocol_last = UINT8_MAX; // unknown
    uint8_t rx_first_last = UINT8_MAX; // unknown

    //-- The buffers

    ~CrsfMbEnvelopeBuffer() {
        if (usbRxFifoPtr) delete usbRxFifoPtr;
        if (inputFifoPtr) delete inputFifoPtr;
        if (outputFifoPtr) delete outputFifoPtr;
    }

    DynamicFifo<uint8_t>* usbRxFifoPtr = nullptr;
    //Fifo<uint8_t, CRSF_MBENVELOPE_USB_RX_FIFO_SIZE>* usbRxFifoPtr = nullptr;

    DynamicFifo<uint8_t>* inputFifoPtr = nullptr;
    DynamicFifo<uint8_t>* outputFifoPtr = nullptr;

    uint32_t rx_fifo_size = 0;
    uint32_t tx_fifo_size = 0;

    bool doLua() { return (inputFifoPtr && outputFifoPtr); }
    bool doVcp() { return (usbRxFifoPtr && usbPluggedInVCPMode()); }

    // used in lua api

    bool inputEnabled() { return (inputFifoPtr); }
    uint32_t inputSize() { return (inputFifoPtr) ? inputFifoPtr->size() : 0; }
    bool inputPop(uint8_t& b) { return  (inputFifoPtr) ? inputFifoPtr->pop(b) : false; }
    void inputClear() { if (inputFifoPtr) inputFifoPtr->clear(); }

    bool outputEnabled() { return (outputFifoPtr); }
    bool outputHasSpace(uint32_t n) { return (outputFifoPtr) ? outputFifoPtr->hasSpace(n) : 0; }
    void outputPush(uint8_t d) { if (outputFifoPtr) outputFifoPtr->push(d); }

    //-- Envelope stuff

    uint8_t protocol = UINT8_MAX; // unknown, not set

    //-- MAVLink

    bool InitMavlink(uint32_t _rx_fifo_size, uint32_t _tx_fifo_size);

    // msg id registration

    uint8_t rx_msg_cnt = 0;
    uint32_t rx_msg[CRSF_MBENVELOPE_MAVLINK_MSG_REGISTRY_SIZE] = {};

    bool RegisterMavlinkMessage(uint32_t _msg_id);
    bool AcceptMavlinkMessage(uint32_t _msg_id);
};

extern CrsfMbEnvelopeBuffer crsfMbEnvelopeBuffer;


// called in telemetry/crossfire.cpp  processCrossfireTelemetryFrame()
bool processCrsfMbEnvelopeFrame(uint8_t* rxBuffer, uint8_t rxBufferCount);


// called in pulses/crossfire.cpp  setupPulsesCrossfire()
enum CrsfTask {
    CRSF_TASK_CREATE_MBENVELOPE = 0,
    CRSF_TASK_OUTPUT_TELEMTRY_BUFFER,
    CRSF_TASK_DEFAULT,
};

CrsfTask selectCrsfTask(bool do1, bool do2, bool do3);

uint8_t createCrsfMbEnvelopeFrame(uint8_t* frame);


#endif


