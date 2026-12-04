module;
#include <vector>
#include <string>
export module ASTNode;

import Memory.SharedPtr;








export namespace ArtifactCore {



 struct Node {
  virtual ~Node() {}
 };

 struct NumberNode : Node {
  double value;
  NumberNode(double v) : value(v) {}
 };

 struct ArrayNode : Node {
  std::vector<SharedPtr<Node>> elements;
 };

 struct VariableNode : Node {
  std::string name;
 };

 struct BinaryNode : Node {
  std::string op; // "+", "-", "*", "/"
  SharedPtr<Node> left;
  SharedPtr<Node> right;
 };

 struct CallNode : Node {
  std::string funcName;
  std::vector<SharedPtr<Node>> args;
 };

 struct IfNode : Node {
  SharedPtr<Node> condition;
  SharedPtr<Node> thenBranch;
  SharedPtr<Node> elseBranch;
 };


};
