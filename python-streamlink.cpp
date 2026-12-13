// ReSharper disable CppMemberFunctionMayBeConst

#include "python-streamlink.h"
#include "obs-streamlink.h"
#include <obs-module.h>

#include <filesystem>
#include <string>
#include <Windows.h>
namespace streamlink {
    bool loaded = false;
    bool loadingFailed = false;

    PyObject* module;
    namespace methods
    {
        PyObject* new_session;
    }

    using ThreadState = PyGILState_STATE;

    ThreadState AcquireThreadState()
    {
        return PyGILState_Ensure();
    }

    void ReleaseThreadState(ThreadState state) {
        PyGILState_Release(state);
    }

    std::string PyStringToString(PyObject* pyStr)
    {
        if (!pyStr)
            return {};
        Py_ssize_t len = 0;
        const char* cstr = PyUnicode_AsUTF8AndSize(pyStr, &len);
        if (!cstr)
        {
            PyErr_Clear();
            return {};
        }
        return std::string(cstr, static_cast<size_t>(len));
    }
    std::string GetExceptionInfo()
    {
        if (!PyErr_Occurred()) return "";
        PyObject* type = nullptr;
        PyObject* value = nullptr;
        PyObject* traceback = nullptr;
        PyErr_Fetch(&type, &value, &traceback);
        PyErr_NormalizeException(&type, &value, &traceback);

        std::string message;
        PyObject* target = value ? value : type;
        if (target)
        {
            PyObject* strObj = PyObject_Str(target);
            if (!strObj)
            {
                PyErr_Clear();
                strObj = PyObject_ASCII(target);
            }
            if (strObj)
            {
                message = PyStringToString(strObj);
                Py_DECREF(strObj);
            }
            else
            {
                PyErr_Clear();
            }
        }
        if (message.empty() && type)
        {
            PyObject* typeStr = PyObject_ASCII(type);
            if (typeStr)
            {
                message = PyStringToString(typeStr);
                Py_DECREF(typeStr);
            }
            else
            {
                PyErr_Clear();
            }
        }

        Py_XDECREF(type);
        Py_XDECREF(value);
        Py_XDECREF(traceback);
        PyErr_Clear();
        return message;
    }
    void LogFailure()
    {
        blog(LOG_ERROR, "[Streamlink Source]: Failed to initialize streamlink plugin: %s", GetExceptionInfo().c_str());
    }

    void Initialize()
    {
        auto FireInitializationFailure = [](const std::string& detail, bool log = true) -> void
        {
            loaded = false;
            loadingFailed = true;
            if (log)
                blog(LOG_ERROR, "[Streamlink Source]: Failed to initialize streamlink plugin: %s", detail.c_str());
        };

        if (!Py_IsInitialized())
        {
            // TODO make this configurable via properties.
            const char* raw_data_path = obs_get_module_data_path(obs_current_module());
            if (!raw_data_path)
                return FireInitializationFailure("obs_get_module_data_path returned null");
            std::filesystem::path python_path =
                std::filesystem::path(raw_data_path) / std::filesystem::path(obs_streamlink_python_ver);
            std::wstring python_home = python_path.wstring();

#if PY_VERSION_HEX >= 0x030B0000
            // Py_SetPythonHome() is deprecated since Python 3.11 and removed
            // in Python 3.13, so configure the interpreter via PyConfig.
            PyConfig config;
            PyConfig_InitPythonConfig(&config);
            config.parse_argv = 0;
            config.use_environment = 0;
            config.write_bytecode = 0;

            PyStatus status = PyConfig_SetString(&config, &config.home, python_home.c_str());
            if (PyStatus_Exception(status))
            {
                const std::string message = status.err_msg ? status.err_msg : "PyConfig_SetString failed";
                PyConfig_Clear(&config);
                return FireInitializationFailure(message);
            }

            status = Py_InitializeFromConfig(&config);
            PyConfig_Clear(&config);
            if (PyStatus_Exception(status))
                return FireInitializationFailure(status.err_msg ? status.err_msg : "Py_InitializeFromConfig failed");

            // Release the GIL so other OBS threads can acquire it through
            // PyGILState_Ensure() (see ThreadGIL).
            PyEval_SaveThread();
#else
            Py_SetPythonHome(python_home.c_str());
            Py_Initialize();
            PyEval_ReleaseThread(PyThreadState_Get());
#endif
        }

        ThreadGIL state;
        module = PyImport_ImportModule("streamlink");
        if (module == nullptr) return FireInitializationFailure(GetExceptionInfo());

        methods::new_session = PyObject_GetAttrString(module, static_cast<const char*>("Streamlink"));
        if (methods::new_session == nullptr) return FireInitializationFailure(GetExceptionInfo());
        if (!PyCallable_Check(methods::new_session))
            return FireInitializationFailure("streamlink.Streamlink is not callable");

        loaded = true;
    }
    
    PyObjectHolder::PyObjectHolder(PyObject* underlying, bool inc) : underlying(underlying)
    {
        if (inc)
            Py_XINCREF(underlying);
    }
    PyObjectHolder::~PyObjectHolder()
    {
        if (underlying != nullptr)
        {
            ThreadGIL state;
            Py_DECREF(underlying);
            underlying = nullptr;
        }
    }
    PyObjectHolder::PyObjectHolder(PyObjectHolder&& another) noexcept
    {
        underlying = another.underlying;
        another.underlying = nullptr;
    }
    PyObjectHolder& PyObjectHolder::operator=(PyObjectHolder&& another) noexcept
    {
        if (this == &another)
            return *this;

        if (underlying != nullptr)
        {
            ThreadGIL state;
            Py_DECREF(underlying);
        }
        underlying = another.underlying;
        another.underlying = nullptr;

        return *this;
    }
    
    Stream::Stream(PyObject* u, bool inc) : PyObjectHolder(u, inc)
    {
    }
    Stream::Stream(Stream&& another) noexcept : PyObjectHolder(std::move(another))
    {
    }
    int Stream::Read(unsigned char* buf, const int len)
    {
        if (underlying == nullptr)
            throw invalid_underlying_object();
        if (buf == nullptr || len <= 0)
            return 0;

        auto iucallable = PyObject_GetAttrString(underlying, "read");
        if (iucallable == nullptr)
        {
            PyErr_Clear();
            throw invalid_underlying_object();
        }
        PyObjectHolder iucallableHolder(iucallable, false);
        if (!PyCallable_Check(iucallable)) throw invalid_underlying_object();

        auto lenObj = PyLong_FromLong(len);
        if (lenObj == nullptr)
            throw call_failure(GetExceptionInfo());
        PyObjectHolder lenGuard(lenObj, false);

        auto args = PyTuple_Pack(1, lenObj);
        if (args == nullptr)
            throw call_failure(GetExceptionInfo());
        PyObjectHolder argsGuard(args, false);

        auto result = PyObject_Call(iucallable, args, nullptr);
        if (result == nullptr)
            throw call_failure(GetExceptionInfo());
        PyObjectHolder resultGuard(result, false);

        char* buf1 = nullptr;
        Py_ssize_t readLen = 0;
        if (PyBytes_AsStringAndSize(result, &buf1, &readLen) < 0)
            throw call_failure(GetExceptionInfo());
        if (readLen < 0 || readLen > len)
            throw call_failure("Stream read returned invalid byte count");
        if (readLen == 0)
            throw stream_ended();

        std::memcpy(buf, buf1, static_cast<size_t>(readLen));
        return static_cast<int>(readLen);
    }
    void Stream::Close()
    {
        if (underlying == nullptr)
            return;

        auto args = PyTuple_New(0);
        if (args == nullptr)
            throw call_failure(GetExceptionInfo());
        PyObjectHolder argsGuard(args, false);

        auto closeCallable = PyObject_GetAttrString(underlying, "close");
        if (closeCallable == nullptr)
        {
            PyErr_Clear();
            throw invalid_underlying_object();
        }
        PyObjectHolder closeCallableHolder(closeCallable, false);
        if (!PyCallable_Check(closeCallable)) throw invalid_underlying_object();

        auto result = PyObject_Call(closeCallable, args, nullptr);
        if (result == nullptr)
            throw call_failure(GetExceptionInfo());
        PyObjectHolder resultGuard(result, false);
    }
    StreamInfo::StreamInfo(std::string name, PyObject* u) : PyObjectHolder(u), name(std::move(name))
    {

    }
    StreamInfo::StreamInfo(StreamInfo&& another) noexcept
        : PyObjectHolder(std::move(another)), name(std::move(another.name))
    {
    }
    std::unique_ptr<Stream> StreamInfo::Open()
    {
        if (underlying == nullptr)
            throw invalid_underlying_object();

        auto callable = PyObject_GetAttrString(underlying, "open");
        if (!callable)
        {
            PyErr_Clear();
            throw invalid_underlying_object();
        }
        PyObjectHolder callableGuard(callable, false);
        if (!PyCallable_Check(callable)) throw invalid_underlying_object();

        auto args = PyTuple_New(0);
        if (args == nullptr)
            throw call_failure(GetExceptionInfo());
        PyObjectHolder argsGuard(args, false);

        auto result = PyObject_Call(callable, args, nullptr);
        if (result == nullptr)
            throw call_failure(GetExceptionInfo());
        return std::make_unique<Stream>(result, false);
    }
    
    ThreadGIL::ThreadGIL()
    {
        state = PyGILState_Ensure();
    }

    ThreadGIL::~ThreadGIL()
    {
        PyGILState_Release(state);
    }
}

streamlink::Session::Session()
{
    if (!loaded) throw not_loaded();
    auto args = PyTuple_New(0);
    if (args == nullptr)
        throw call_failure(GetExceptionInfo());
    PyObjectHolder argsGuard(args, false);

    underlying = PyObject_Call(methods::new_session, args, nullptr);
    if (underlying == nullptr)
        throw call_failure(GetExceptionInfo());

    set_option = PyObject_GetAttrString(underlying, "set_option");
    if (set_option == nullptr) throw call_failure(GetExceptionInfo());
    set_optionGuard = PyObjectHolder(set_option, false);
    if (!PyCallable_Check(set_option)) throw invalid_underlying_object();
}


streamlink::Session::~Session()
{
}


namespace streamlink {
    std::map<std::string, StreamInfo> Session::GetStreamsFromUrl(const std::string& url)
    {
        if (!loaded) throw not_loaded();
        if (underlying == nullptr) throw invalid_underlying_object();

        auto streamsCallable = PyObject_GetAttrString(underlying, "streams");
        if (streamsCallable == nullptr) throw call_failure(GetExceptionInfo());
        PyObjectHolder streamsCallableGuard(streamsCallable, false);
        if (!PyCallable_Check(streamsCallable)) throw invalid_underlying_object();

        auto urlStrObj = PyUnicode_FromStringAndSize(url.c_str(), static_cast<Py_ssize_t>(url.size()));
        if (urlStrObj == nullptr) throw call_failure(GetExceptionInfo());
        PyObjectHolder urlStrObjGuard(urlStrObj, false);

        auto args = PyTuple_Pack(1, urlStrObj);
        if (args == nullptr) throw call_failure(GetExceptionInfo());
        PyObjectHolder argsGuard(args, false);

        auto result = PyObject_Call(streamsCallable, args, nullptr);
        if (result == nullptr)
            throw call_failure(GetExceptionInfo());
        PyObjectHolder resultGuard(result, false);

        auto items = PyDict_Items(result);
        if (items == nullptr)
            throw call_failure(GetExceptionInfo());
        PyObjectHolder itemsGuard(items, false);

        const Py_ssize_t size = PyList_Size(items);
        std::map<std::string, StreamInfo> ret;
        for (Py_ssize_t i = 0; i < size; i++)
        {
            auto itemTuple = PyList_GetItem(items, i); // borrowed
            if (!itemTuple || PyTuple_Size(itemTuple) != 2) continue;
            auto nameObj = PyTuple_GetItem(itemTuple, 0);
            auto valueObj = PyTuple_GetItem(itemTuple, 1); // no need to +ref, done by `StreamInfo` ctor
            auto name = PyStringToString(nameObj);
            if (name.empty() || !valueObj) continue;
            
            ret.emplace(std::piecewise_construct, std::forward_as_tuple(name), std::forward_as_tuple(name, valueObj));
        }
        return ret;
    }
}

void streamlink::Session::SetOption(std::string const& name, PyObject* value)
{
    if (!loaded) throw not_loaded();
    if (value == nullptr) throw call_failure(GetExceptionInfo());

    auto nameObj = PyUnicode_FromStringAndSize(name.c_str(), static_cast<Py_ssize_t>(name.size()));
    if (nameObj == nullptr) throw call_failure(GetExceptionInfo());
    PyObjectHolder nameObjGuard(nameObj, false);

    auto args = PyTuple_Pack(2, nameObj, value);
    if (args == nullptr) throw call_failure(GetExceptionInfo());
    PyObjectHolder argsGuard(args, false);

    auto result = PyObject_Call(set_option, args, nullptr);
    if (result == nullptr)
        throw call_failure(GetExceptionInfo());
    PyObjectHolder resultGuard(result, false);
}

void streamlink::Session::SetOptionString(std::string const& name, std::string const& value)
{
    auto valueObj = PyUnicode_FromStringAndSize(value.c_str(), static_cast<Py_ssize_t>(value.size()));
    if (valueObj == nullptr) throw call_failure(GetExceptionInfo());
    PyObjectHolder valueObjGuard(valueObj, false);
    SetOption(name, valueObj);
}

void streamlink::Session::SetOptionDouble(std::string const& name, double value)
{
    auto valueObj = PyFloat_FromDouble(value);
    if (valueObj == nullptr) throw call_failure(GetExceptionInfo());
    PyObjectHolder valueObjGuard(valueObj, false);
    SetOption(name, valueObj);
}

void streamlink::Session::SetOptionInt(std::string const& name, long long value)
{
    auto valueObj = PyLong_FromLongLong(value);
    if (valueObj == nullptr) throw call_failure(GetExceptionInfo());
    PyObjectHolder valueObjGuard(valueObj, false);
    SetOption(name, valueObj);
}

void streamlink::Session::SetOptionBool(std::string const& name, bool value)
{
    auto valueObj = PyBool_FromLong(value);
    if (valueObj == nullptr) throw call_failure(GetExceptionInfo());
    PyObjectHolder valueObjGuard(valueObj, false);
    SetOption(name, valueObj);
}
