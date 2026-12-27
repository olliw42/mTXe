/*
  OlliW42
*/

#pragma once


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

