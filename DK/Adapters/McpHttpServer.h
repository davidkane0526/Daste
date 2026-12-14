#pragma once
#include "../Services/McpHttpControl.h"
#include <memory>

namespace dk::app {
class IMcpSession;
class McpHttpServer final:public IMcpHttpControl {
 struct Impl;
 IMcpSession& host_;
 std::unique_ptr<Impl> impl_;
 HttpState last_=HttpState::off;
public:
 explicit McpHttpServer(IMcpSession&)noexcept;
 ~McpHttpServer()override;
 McpHttpServer(const McpHttpServer&)=delete;
 McpHttpServer& operator=(const McpHttpServer&)=delete;
 McpHttpStatus status()const noexcept override;
 bool start(const McpHttpOptions&,bool confirmed)noexcept override;
 bool start(const McpHttpOptions&,bool confirmed,const std::string& credential,std::int64_t expiresUnix)noexcept override;
 void stop()noexcept override;
 bool rotate(bool confirmed)noexcept override;
 bool rotate(bool confirmed,std::int64_t expiresUnix)noexcept override;
 std::string configuration(bool confirmed)const override;
 std::string credential(bool confirmed)const override;
};
}
