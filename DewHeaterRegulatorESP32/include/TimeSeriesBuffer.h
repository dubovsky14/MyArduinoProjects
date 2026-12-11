#pragma once

#include "shared_scoped_locks.h"

#include <cstdint>

#include <vector>
#include <array>
#include <shared_mutex>


template <typename DataType, size_t DataSize, typename TimeType>
class TimeSeriesBuffer;

template <typename DataType, size_t DataSize, typename TimeType = std::uint32_t>
class TimeSeriesFrozenBuffer    {
    public:
        TimeSeriesFrozenBuffer(std::shared_mutex *main_buffer_mutex, const TimeSeriesBuffer<DataType, DataSize, TimeType> *buffer) {
            m_lock = std::make_shared<SharedMutexRAIIShared>(main_buffer_mutex);
            m_buffer = buffer;
        };

        const TimeSeriesBuffer<DataType, DataSize, TimeType>& get_buffer() const {
            return *m_buffer;
        };

    private:
        std::shared_ptr<SharedMutexRAIIShared> m_lock = nullptr;
        const TimeSeriesBuffer<DataType, DataSize, TimeType> *m_buffer = nullptr;
};

namespace {
    template <typename T, size_t N>
    std::array<T, N> operator+(const std::array<T, N>& lhs, const std::array<T, N>& rhs) {
        std::array<T, N> result;
        for (size_t i = 0; i < N; ++i) {
            result[i] = lhs[i] + rhs[i];
        }
        return result;
    };

    template <typename T, size_t N>
    std::array<T, N>& operator+=(std::array<T, N>& lhs, const std::array<T, N>& rhs) {
        for (size_t i = 0; i < N; ++i) {
            lhs[i] += rhs[i];
        }
        return lhs;
    }

    template <typename T, size_t N>
    std::array<T, N> operator/(const std::array<T, N>& lhs, size_t rhs) {
        std::array<T, N> result;
        for (size_t i = 0; i < N; ++i) {
            result[i] = lhs[i] / rhs;
        }
        return result;
    }

    template <typename T, size_t N>
    std::array<T, N>& operator/=(std::array<T, N>& lhs, size_t rhs) {
        for (size_t i = 0; i < N; ++i) {
            lhs[i] /= rhs;
        }
        return lhs;
    }
}

template <typename DataType, size_t DataSize, typename TimeType = std::uint32_t>
class TimeSeriesBuffer {
    public:
        TimeSeriesBuffer(size_t buffer_size)        {
            m_data_buffer.resize(buffer_size);
            m_time_buffer.resize(buffer_size);
            for (DataType &val : m_current_sample) {
                val = 0;
            }
        };

        TimeSeriesBuffer() = delete;

        void push(const std::array<DataType, DataSize>& data, TimeType time) {
            {
                SharedMutexRAIIExclusive lock(&m_mutex_current_sample);
                m_current_sample += data;
                m_current_sample_time += time;
                m_current_sample_size++;
            }
            check_current_sample_and_process_if_needed();
        }

        size_t size() const {
            SharedMutexRAIIShared lock(&m_mutex_main_buffer);
            return m_index;
        }

        size_t current_sample_size() const {
            SharedMutexRAIIShared lock(&m_mutex_current_sample);
            return m_current_sample_size;
        }

        size_t current_sample_rate() const {
            SharedMutexRAIIShared lock(&m_mutex_current_sample);
            return m_current_sample_size_limit;
        }

        TimeType get_time_at_index(size_t index) const {
            SharedMutexRAIIShared lock(&m_mutex_main_buffer);
            if (index >= m_index) {
                throw std::out_of_range("Index out of range");
            }
            return m_time_buffer[index];
        }

        const std::array<DataType, DataSize>& get_data_at_index(size_t index) const {
            SharedMutexRAIIShared lock(&m_mutex_main_buffer);
            if (index >= m_index) {
                throw std::out_of_range("Index out of range");
            }
            return m_data_buffer[index];
        }

        bool latest(std::array<DataType, DataSize>* data, TimeType* time) const {
            SharedMutexRAIIShared lock(&m_mutex_main_buffer);
            if (m_index == 0) {
                return false;
            }
            *data = m_data_buffer[m_index - 1];
            *time = m_time_buffer[m_index - 1];
            return true;
        }

        TimeSeriesFrozenBuffer<DataType, DataSize> get_frozen() const {
            SharedMutexRAIIShared lock(&m_mutex_main_buffer);
            return TimeSeriesFrozenBuffer<DataType, DataSize>(&m_mutex_main_buffer, this);
        }


    private:
        std::vector<std::array<DataType, DataSize>> m_data_buffer; // Dynamic size buffer
        std::vector<TimeType> m_time_buffer; // Dynamic size buffer for timestamps
        size_t m_resample_rate = 2; // Default resample rate

        size_t m_index = 0; // Current index in the buffer

        size_t m_current_sample_size_limit = 1;
        size_t m_current_sample_size = 0;
        std::array<DataType, DataSize> m_current_sample;
        std::uint64_t m_current_sample_time = 0;

        mutable std::shared_mutex m_mutex_main_buffer;
        mutable std::shared_mutex m_mutex_current_sample;

        void check_current_sample_and_process_if_needed() {
            SharedMutexRAIIExclusive lock(&m_mutex_current_sample);
            if (m_current_sample_size < m_current_sample_size_limit)    return;

            SharedMutexRAIIExclusive main_lock(&m_mutex_main_buffer);

            if (m_index >= m_data_buffer.size()) {
                resample_main_buffer();
                m_current_sample_size_limit *= m_resample_rate;
            }

            m_data_buffer[m_index] = m_current_sample/m_current_sample_size;
            m_time_buffer[m_index] = m_current_sample_time/m_current_sample_size;
            m_index++;


            m_current_sample_size = 0;
            m_current_sample_time = 0;
            for (DataType &val : m_current_sample) {
                val = 0;
            }

        };

        void resample_main_buffer() {
            const size_t n_targets = (m_index + m_resample_rate - 1) / m_resample_rate;
            for (size_t i_target = 0; i_target < n_targets; i_target++) {
                size_t n_samples = 1;
                m_data_buffer[i_target] = m_data_buffer [i_target * m_resample_rate];
                uint64_t time_sum       = m_time_buffer [i_target * m_resample_rate];

                for (size_t i_source = 1 + i_target * m_resample_rate; i_source < (i_target + 1) * m_resample_rate && i_source < m_index; i_source++) {
                    m_data_buffer[i_target] += m_data_buffer[i_source];
                    time_sum += m_time_buffer[i_source];
                    n_samples++;
                }

                m_time_buffer[i_target] = time_sum / n_samples;
                m_data_buffer[i_target] /= n_samples;
            }
            m_index = n_targets;
        }


};