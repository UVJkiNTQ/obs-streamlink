#pragma once

#include <corecrt.h>

#define PY_SSIZE_T_CLEAN
#ifdef _DEBUG
#define STREAMLINK_DEBUG
#endif

#undef _DEBUG  // NOLINT(clang-diagnostic-reserved-macro-identifier)
//#ifdef STREAMLINK_DEBUG // requires debugging version of Python
//#define Py_REF_DEBUG
//#endif
#include <Python.h>

#ifdef STREAMLINK_DEBUG
#define _DEBUG
#endif

#include <string>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
namespace streamlink {
    extern bool loaded;
    extern bool loadingFailed;

    extern PyObject* module;
    namespace methods
    {
        extern PyObject* new_session;
    }

    class ThreadGIL {
        PyGILState_STATE state;
    public:
        ThreadGIL();
        ~ThreadGIL();

        ThreadGIL(const ThreadGIL&) = delete;
        ThreadGIL(ThreadGIL&&) = delete;
        ThreadGIL& operator=(const ThreadGIL&) = delete;
        ThreadGIL& operator=(ThreadGIL&&) = delete;
    };

    std::string PyStringToString(PyObject* pyStr);

    std::string GetExceptionInfo();

    void LogFailure();

    void Initialize();

    class PyObjectHolder
    {
    public:
        PyObject* underlying;
        PyObjectHolder() : PyObjectHolder(nullptr, false) {}
        PyObjectHolder(PyObject* underlying, bool inc = true);
        virtual ~PyObjectHolder();
        PyObjectHolder(const PyObjectHolder&) = delete;
        PyObjectHolder& operator=(const PyObjectHolder&) = delete;
        PyObjectHolder(PyObjectHolder&& another) noexcept;

        PyObjectHolder& operator=(PyObjectHolder&& another) noexcept;
    };
    class not_loaded : public std::runtime_error
    {
    public:
        not_loaded() : std::runtime_error("Streamlink Python runtime is not loaded") {}
    };
    class call_failure : public std::runtime_error
    {
    public:
        call_failure() : std::runtime_error("") {}

        explicit call_failure(char const* message)
            : std::runtime_error(message ? message : "")
        { }

        explicit call_failure(std::string const& message)
            : std::runtime_error(message)
        { }
    };
    class invalid_underlying_object : public std::runtime_error
    {
    public:
        invalid_underlying_object() : std::runtime_error("Invalid underlying Python object") {}
    };
    class stream_ended : public std::runtime_error
    {
    public:
        stream_ended() : std::runtime_error("Stream ended") {}
    };

    class Stream : public PyObjectHolder
    {
    public:
        explicit Stream(PyObject* u, bool inc = false);

        Stream(const Stream&) = delete;
        Stream& operator=(const Stream&) = delete;
        Stream(Stream&& another) noexcept;

        int Read(unsigned char* buf, const int len);
        void Close();

    };

    class StreamInfo : public PyObjectHolder
    {
    public:
        std::string name;
        StreamInfo(std::string name, PyObject* u);
        StreamInfo(StreamInfo&& another) noexcept;

        std::unique_ptr<Stream> Open();
    };

    class Session : public PyObjectHolder {
    private:
        PyObject* set_option;
        PyObjectHolder set_optionGuard;
    public:
        Session();
        ~Session() override;

        std::map<std::string, StreamInfo> GetStreamsFromUrl(std::string const& url);

        void SetOption(std::string const& name, PyObject* value);
        void SetOptionString(std::string const& name, std::string const& value);
        void SetOptionDouble(std::string const& name, double value);
        void SetOptionInt(std::string const& name, long long value);
        void SetOptionBool(std::string const& name, bool value);
    };
}