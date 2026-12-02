//===- IR2ScoreModel.cpp - Protean Compiler                      //-------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Copyright (C) 2024. Huawei Technologies Co., Ltd. All rights reserved.
//
//===----------------------------------------------------------------------===//
//
// This file implements the interface between ACPO and ML-guided optimizations.
// It delegates decision making to inference with a pre-trained model.
//
//===----------------------------------------------------------------------===//

#include "IR2Score.h"
#include "llvm/IR/LLVMContext.h"

using namespace llvm;

#define DEBUG_TYPE "ir2score"

IR2ScoreModel::IR2ScoreModel(LLVMContext *Context, bool UseAOT,
                             OptimizationRemarkEmitter *ORE, bool UseML,
                             IR2ScoreModelEnum ChosenModel)
    : ACPOModel(ORE, UseML), ChosenModel(ChosenModel) {
  setContextPtr(Context);
  if (UseAOT) {
    setMLIF(createPersistentCompiledMLIF());
  } else {
    setMLIF(createPersistentPythonMLIF());
  }
  UseAOTModel = UseAOT;
  std::shared_ptr<ACPOMLInterface> MLIF = getMLIF();
  MLIF->setSimulatedAnnealing(true);
}

IR2ScoreModel::~IR2ScoreModel() {}
void IR2ScoreModel::setMLCustomFeatures(
    std::vector<std::pair<std::string, std::string>> FeatureValues) {
  CustomFeatureValues = FeatureValues;
}

void IR2ScoreModel::setContext(LLVMContext *Context) { setContextPtr(Context); }

void IR2ScoreModel::sendCustomFeatures() {
  // Get an ACPOMLInterface to communicate with the Python side
  std::shared_ptr<ACPOMLInterface> MLIF = getMLIF();
  switch (ChosenModel) {
  case IR2ScoreModelEnum::Protean:
    MLIF->initializeFeatures("IR2SCOREPROTEAN", CustomFeatureValues);
    break;
  case IR2ScoreModelEnum::IR2Vec:
    MLIF->initializeFeatures("IR2SCOREIR2VEC", CustomFeatureValues);
    break;
  case IR2ScoreModelEnum::Dual:
    MLIF->initializeFeatures("IR2SCOREDUAL", CustomFeatureValues);
    break;
  }
}

size_t IR2ScoreModel::getModelFeaturesSize() {
  std::string ModelFile;

  switch (ChosenModel) {
  case IR2ScoreModelEnum::Protean:
    ModelFile = "model-ir2scoreprotean.acpo";
    break;
  case IR2ScoreModelEnum::IR2Vec:
    ModelFile = "model-ir2scoreir2vec.acpo";
    break;
  case IR2ScoreModelEnum::Dual:
    ModelFile = "model-ir2scoredual.acpo";
    break;
  }

  std::shared_ptr<llvm::ACPOMLCPPInterface> CppInterface =
      std::make_shared<llvm::ACPOMLCPPInterface>();
  return CppInterface->getModelFeaturesSize(ModelFile);
}

std::unique_ptr<ACPOAdvice> IR2ScoreModel::getAdviceML() {
  // get performance results from module metadata
  // Get module flags
  std::shared_ptr<ACPOMLInterface> MLIF = getMLIF();
  std::unique_ptr<ACPOAdvice> Score = std::make_unique<ACPOAdvice>();
  assert(MLIF != nullptr);

  std::string ModelFile;
  std::string OutputName;
  std::string ModelName;

  // setup model loading here
  switch (ChosenModel) {
  case IR2ScoreModelEnum::Protean:
    ModelFile = "model-ir2scoreprotean.acpo";
    OutputName = "IRSCORE";
    ModelName = "IR2SCOREPROTEAN";
    break;
  case IR2ScoreModelEnum::IR2Vec:
    ModelFile = "model-ir2scoreir2vec.acpo";
    OutputName = "IRSCORE";
    ModelName = "IR2SCOREIR2VEC";
    break;
  case IR2ScoreModelEnum::Dual:
    ModelFile = "model-ir2scoredual.acpo";
    OutputName = "IRSCORE";
    ModelName = "IR2SCOREDUAL";
    break;
  }

  LLVM_DEBUG(llvm::dbgs() << "Loading " << ModelName << " Model..\n");
  if (!MLIF->loadModel(ModelFile)) {
    LLVM_DEBUG(llvm::dbgs()
               << "IR2SCORE Model not loaded. "
               << "Did you export BISHENG_ACPO_DIR to $LLVM_DIR/acpo ?\n"
               << "Falling back to default advisor. \n");
    return NULL;
  }
  LLVM_DEBUG(llvm::dbgs() << "Loading features for IR2ScoreModel..\n");
  if (!MLIF->initializeFeatures(ModelName, CustomFeatureValues)) {
    LLVM_DEBUG(llvm::dbgs()
               << "Features not initialized. "
               << "Did you export BISHENG_ACPO_DIR to $LLVM_DIR/acpo ?\n"
               << "Falling back to default advisor. \n");
    return NULL;
  }
  bool ModelRunOK = MLIF->runModel(ModelName);
  assert(ModelRunOK);
  float IRScore = MLIF->getModelResultF(OutputName);
  LLVM_DEBUG(llvm::dbgs() << "Found IRScore: " << IRScore << '\n');
  assert(getContextPtr() != nullptr);
  Score->addField(
      "IRSCORE",
      ConstantFP::get(Type::getFloatTy(*(getContextPtr())), (float)IRScore));
  return Score;
}

std::unique_ptr<ACPOAdvice> IR2ScoreModel::getAdviceNoML() {
  // Use the advisor used by default inlining
  return NULL;
}
