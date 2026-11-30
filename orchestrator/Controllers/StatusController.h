#pragma once
#include <drogon/HttpController.h>

class StatusController : public drogon::HttpController<StatusController> {
public:
	METHOD_LIST_BEGIN
		ADD_METHOD_TO(StatusController::status, "/api/status", drogon::Get);
	METHOD_LIST_END

	void status(const drogon::HttpRequestPtr& req, std::function<void(const drogon::HttpResponsePtr&)> && callback);
};