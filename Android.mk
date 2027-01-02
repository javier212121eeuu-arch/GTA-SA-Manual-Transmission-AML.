LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := ManualTransmissionAML64
LOCAL_SRC_FILES := src/main.cpp src/Transmission.cpp
LOCAL_CPPFLAGS += -std=c++17 -O2 -Wall -Wextra -fvisibility=hidden
LOCAL_C_INCLUDES += $(LOCAL_PATH)/external/aml-psdk
LOCAL_C_INCLUDES += $(LOCAL_PATH)/external/aml-psdk/aml-psdk
LOCAL_C_INCLUDES += $(LOCAL_PATH)/external/aml-core
LOCAL_C_INCLUDES += $(LOCAL_PATH)/external/sautils
LOCAL_LDLIBS += -llog
include $(BUILD_SHARED_LIBRARY)
