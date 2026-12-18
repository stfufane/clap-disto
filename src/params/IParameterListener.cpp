#include "IParameterListener.h"

#include "Parameter.h"

namespace stfefane::params {

IParameterListener::IParameterListener(Parameter* param) : mParam(param) {
    if (mParam) {
        mParam->addListener(this);
    }
}

IParameterListener::~IParameterListener() {
    if (mParam) {
        mParam->removeListener(this);
    }
}

void ParameterAttachment::onParameterUpdated(double new_value) {
    if (mUpdateCallback) {
        mUpdateCallback(mParam, new_value);
    }
}

} // namespace stfefane::params
