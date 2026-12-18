#pragma once

#include <functional>

namespace stfefane::params {
class Parameter;

class IParameterListener {
public:
    explicit IParameterListener(Parameter* param);
    virtual ~IParameterListener();

    // The parameter keeps a pointer to its listeners: they can't be copied or moved.
    IParameterListener(const IParameterListener&) = delete;
    IParameterListener& operator=(const IParameterListener&) = delete;

    virtual void onParameterUpdated(double new_value) = 0;
protected:
    Parameter* mParam = nullptr;
};

class ParameterAttachment : public IParameterListener {
    using UpdateCallback = std::function<void(Parameter*, double)>;
public:
    explicit ParameterAttachment(Parameter* param, UpdateCallback update_callback)
        : IParameterListener(param), mUpdateCallback(std::move(update_callback)) {}

    void onParameterUpdated(double new_value) override;

private:
    UpdateCallback mUpdateCallback;
};

}