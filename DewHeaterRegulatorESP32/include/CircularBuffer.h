#pragma once

#include "shared_scoped_locks.h"

#include <array>
#include <vector>
#include <shared_mutex>


template <typename T, unsigned int N>
class CircularBuffer;

template <typename T, unsigned int N>
class FrozenBuffer {
    public:
        FrozenBuffer(std::shared_mutex *buffer_mutex, const CircularBuffer<T, N> *buffer) {
            m_lock = std::make_shared<SharedMutexRAIIShared>(buffer_mutex);
            m_buffer = buffer;
        };

        const CircularBuffer<T, N>& get_buffer() const {
            return *m_buffer;
        };

    private:
        std::shared_ptr<SharedMutexRAIIShared> m_lock = nullptr;
        const CircularBuffer<T, N> *m_buffer = nullptr;
};

template <typename T, unsigned int N>
class CircularBuffer {
    public:
        CircularBuffer() {
            m_current_index = 0;
            m_current_size = 0;
        }

        void push(const T& item) {
            SharedMutexRAIIExclusive write_lock(&m_shared_mutex);
            m_buffer[m_current_index] = item;
            m_current_index = (m_current_index + 1) % N;
            if (m_current_size < N) {
                m_current_size++;
            }
        }

        const T& latest() const {
            SharedMutexRAIIShared lock(&m_shared_mutex);
            const unsigned int latestIndex = (m_current_index == 0 ? N : m_current_index) - 1;
            return m_buffer[latestIndex];
        }

        bool latest(T *item) const {
            SharedMutexRAIIShared read_lock(&m_shared_mutex);
            if (m_current_size == 0) {
                return false;
            }
            *item = this->latest();
            return true;
        }

        unsigned int size() const {
            SharedMutexRAIIShared read_lock(&m_shared_mutex);
            return m_current_size;
        }

        unsigned int capacity() const {
            return N;
        }

        std::vector<T> get_latest_n(unsigned int n = N) const {
            SharedMutexRAIIShared read_lock(&m_shared_mutex);
            if (n > m_current_size) {
                n = m_current_size;
            }
            std::vector<T> result(n);
            for (unsigned int i = 0; i < n; ++i) {
                unsigned int index = (m_current_index + N - n + i) % N;
                result.at(i) = m_buffer[index];
            }
            return result;
        }

        bool empty() const {
            SharedMutexRAIIShared read_lock(&m_shared_mutex);
            return m_current_size == 0;
        }

        FrozenBuffer<T, N> get_frozen() const {
            return FrozenBuffer<T, N>(&m_shared_mutex, this);
        };

        const T& operator[](unsigned int index) const {
            SharedMutexRAIIShared read_lock(&m_shared_mutex);
            if (index >= m_current_size) {
                throw std::out_of_range("Index out of range");
            }
            unsigned int actual_index = (m_current_index + N - m_current_size + index) % N;
            return m_buffer[actual_index];
        }

    private:
        std::array<T, N> m_buffer;
        unsigned int m_current_index = 0;
        unsigned int m_current_size = 0;
        mutable std::shared_mutex m_shared_mutex;
};