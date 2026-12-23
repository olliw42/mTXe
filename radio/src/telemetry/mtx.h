/*
  OlliW42
*/

#pragma once


#if defined(CROSSFIRE)

//#include "edgetx.h"



// CrsfMbEnvelope serial port
void crsfMbEnvelopeSetSerialDriver(void* ctx, const etx_serial_driver_t* drv);
void crsfMbEnvelopeWakeup();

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




// Note: One can't do auto fifo = new Fifo<uint8_t, size>(); with variable size-
// It works with auto fifo = new Fifo<uint8_t, FIFO_SIZE>(); but not with a run time variable.
// Hence this DynamicFifo is needed.
// usage:
//   DynamicFifo<uint8_t> fifo(128);
//   DynamicFifo<uint8_t>* fifo = nullptr;
//   fifo = new DynamicFifo<uint8_t>(128);
// created with help by free ChatGPT

template <class T>
class DynamicFifo
{
  public:

    explicit DynamicFifo(uint32_t size):
        fifo(nullptr),
        N(size),
        widx(0),
        ridx(0)
    {
        if (N > 1 && !(N & (N - 1))) {
            fifo = new T[N];
        }
        else {
            N = 0;
        }
    }

    ~DynamicFifo()
    {
        delete[] fifo;
    }

    // do not allow copying and moving
    DynamicFifo(const DynamicFifo&) = delete;
    DynamicFifo& operator=(const DynamicFifo&) = delete;
    DynamicFifo(DynamicFifo&&) = delete;
    DynamicFifo& operator=(DynamicFifo&&) = delete;

    void clear()
    {
        widx = ridx = 0;
    }

    void push(T element)
    {
        uint32_t next = nextIndex(widx);
        if (next != ridx) {
            fifo[widx] = element;
            widx = next;
        }
    }

    void skip()
    {
        ridx = nextIndex(ridx);
    }

    bool pop(T & element)
    {
      if (isEmpty()) {
          return false;
      }
      else {
          element = fifo[ridx];
          ridx = nextIndex(ridx);
          return true;
      }
    }

    bool isEmpty() const
    {
        return (ridx == widx);
    }

    bool isFull() const
    {
        uint32_t next = nextIndex(widx);
        return (next == ridx);
    }

    uint32_t size() const
    {
        return (N + widx - ridx) & (N - 1);
    }

    bool hasSpace(uint32_t n) const
    {
        return (N > (size() + n));
    }

    bool probe(T & element) const
    {
        if (isEmpty()) {
            return false;
        }
        else {
            element = fifo[ridx];
            return true;
        }
    }

    T * buffer()
    {
        return fifo;
    }

  protected:
    T * fifo;
    uint32_t N;
    volatile uint32_t widx;
    volatile uint32_t ridx;

    inline uint32_t nextIndex(uint32_t idx) const
    {
        return (idx + 1) & (N - 1);
    }
};


#define MAVLINK_MSG_REGISTRY_SIZE  32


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

    //-- the buffers

    ~CrsfMbEnvelopeBuffer() { delete inputFifoPtr; delete outputFifoPtr; }

    enum FifoAllocatee {
        ALLOCATEE_NONE = 0,
        ALLOCATEE_LUA,
        ALLOCATEE_VCP,
    };
    FifoAllocatee fifoAllocatee = ALLOCATEE_NONE;

    DynamicFifo<uint8_t>* inputFifoPtr = nullptr;
    DynamicFifo<uint8_t>* outputFifoPtr = nullptr;

    uint32_t rx_fifo_size = 0;
    uint32_t tx_fifo_size = 0;

    // used in lua api
#if 0
    bool inputEnabled() { return false; }
    uint32_t inputSize() { return 0; }
    bool inputPop(uint8_t& b) { return false; }
    void inputClear() {}
    bool outputEnabled() { return false; }
    bool outputHasSpace(uint32_t n) { return 0; }
    void outputPush(uint8_t d) {}
#else
    bool inputEnabled() { return (inputFifoPtr && fifoAllocatee == ALLOCATEE_LUA); }
    uint32_t inputSize() { return (inputFifoPtr) ? inputFifoPtr->size() : 0; }
    bool inputPop(uint8_t& b) { return  (inputFifoPtr) ? inputFifoPtr->pop(b) : false; }
    void inputClear() { if (inputFifoPtr) inputFifoPtr->clear(); }

    bool outputEnabled() { return (outputFifoPtr && fifoAllocatee == ALLOCATEE_LUA); }
    bool outputHasSpace(uint32_t n) { return (outputFifoPtr) ? outputFifoPtr->hasSpace(n) : 0; }
    void outputPush(uint8_t d) { if (outputFifoPtr) outputFifoPtr->push(d); }
#endif

    // used by crsf task scheduler
    uint32_t outputSize(void) { return (outputFifoPtr) ? outputFifoPtr->size() : 0; }

    //-- USB

    bool InitUsb();

    //-- envelope stuff

    uint8_t protocol = UINT8_MAX; // unknown, not set

    //-- MAVLink

    bool InitMavlink(uint32_t _rx_fifo_size, uint32_t _tx_fifo_size);

    // msg id registration
    uint8_t rx_msg_cnt = 0;
    uint32_t rx_msg[MAVLINK_MSG_REGISTRY_SIZE] = {};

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


