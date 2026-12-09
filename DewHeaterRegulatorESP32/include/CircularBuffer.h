#pragma once

#include <array>
#include <vector>
#include <mutex>


template <typename T, unsigned int N>
class CircularBuffer {
    public:
        CircularBuffer() {
            m_current_index = 0;
            m_current_size = 0;
        }

        void push(const T& item) {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_buffer[m_current_index] = item;
            m_current_index = (m_current_index + 1) % N;
            if (m_current_size < N) {
                m_current_size++;
            }
        }

        const T& latest() const {
            std::lock_guard<std::mutex> lock(m_mutex);
            const unsigned int latestIndex = (m_current_index == 0 ? N : m_current_index) - 1;
            return m_buffer[latestIndex];
        }

        bool latest(T *item) const {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_current_size == 0) {
                return false;
            }
            *item = this->latest();
            return true;
        }

        unsigned int size() const {
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_current_size;
        }

        unsigned int capacity() const {
            return N;
        }

        std::vector<T> get_latest_n(unsigned int n = N) const {
            std::lock_guard<std::mutex> lock(m_mutex);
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
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_current_size == 0;
        }

    private:
        std::array<T, N> m_buffer;
        unsigned int m_current_index = 0;
        unsigned int m_current_size = 0;
        mutable std::mutex m_mutex;
};